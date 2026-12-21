/* h6_hidpad.h - joysticks and gamepads: where a HID report keeps stick, hat
 * and buttons, and what they say (h6_usb.c; tests/test_h6_hidpad.c on the PC).
 *
 * Written from the USB HID 1.11 specification.
 * SPDX-License-Identifier: MIT
 */
#ifndef H6_HIDPAD_H
#define H6_HIDPAD_H
#include <stdint.h>

struct hid_field { uint16_t at; uint8_t bits, id; int32_t lo, hi; };   /* bits 0: not there */
struct hidpad { uint8_t ok, ids, nbtn; struct hid_field x, y, hat, btn[16]; };
enum { PAD_LEFT = 1 << 16, PAD_RIGHT = 1 << 17, PAD_UP = 1 << 18, PAD_DOWN = 1 << 19 };    /* above the buttons */

/* 1: a joystick or gamepad with at least one direction and one button */
static int hidpad_parse(struct hidpad *p, const uint8_t *d, uint32_t len)
{
    static const struct hidpad none;
    struct { uint8_t id; uint16_t bits; } pos[16];
    struct glob { uint32_t page, size, count, id; int32_t lo, hi; uint32_t rawhi; } g = { 0 }, stack[4];
    uint32_t npos = 0, sp = 0, use[16], nuse = 0, umin = 0, umax = 0, range = 0;
    int depth = 0, pad = 0;
    *p = none;
    for (uint32_t o = 0; o < len; ) {
        uint32_t b = d[o++], n = b & 3u, v = 0;
        if (b == 0xfeu) return 0;
        if (n == 3u) n = 4u;
        if (n > len - o) return 0;
        for (uint32_t i = 0; i < n; i++) v |= (uint32_t)d[o + i] << (8u * i);
        o += n;
        int32_t sv = n == 1 ? (int8_t)v : n == 2 ? (int16_t)v : (int32_t)v;
        switch (b & 0xfcu) {
        case 0x04: g.page = v; break;
        case 0x14: g.lo = sv; break;
        case 0x24: g.hi = sv; g.rawhi = v; break;
        case 0x74: g.size = v; break;
        case 0x84: g.id = v & 0xffu; p->ids = 1; break;
        case 0x94: g.count = v; break;
        case 0xa4: if (sp < 4) stack[sp++] = g; break;
        case 0xb4: if (sp) g = stack[--sp]; break;
        case 0x08: if (nuse < 16u) use[nuse++] = n == 4u ? v : (g.page << 16 | v); break;
        case 0x18: umin = n == 4u ? v : (g.page << 16 | v); range |= 1u; break;
        case 0x28: umax = n == 4u ? v : (g.page << 16 | v); range |= 2u; break;
        case 0xa0:
            depth++;
            if (!pad && v == 1u && nuse && (use[0] == 0x10004u || use[0] == 0x10005u)) pad = depth;
            nuse = range = 0; break;
        case 0xc0:
            if (pad == depth) pad = 0;
            if (depth) depth--;
            nuse = range = 0; break;
        case 0x80: {
            uint32_t k = 0;
            while (k < npos && pos[k].id != g.id) k++;
            if (k == npos) {
                if (npos == 16u) return 0;
                pos[npos].id = (uint8_t)g.id; pos[npos++].bits = g.id ? 8u : 0u;
            }
            if (g.size > 32u || g.count > 512u || pos[k].bits + g.size * g.count > 4096u) return 0;
            for (uint32_t i = 0; pad && !(v & 1u) && (v & 2u) && i < g.count; i++) {       /* data, variable */
                uint32_t u = nuse ? use[i < nuse ? i : nuse - 1u] : range == 3u && umin + i <= umax ? umin + i : 0;
                struct hid_field *f = u == 0x10030u ? &p->x : u == 0x10031u ? &p->y : u == 0x10039u ? &p->hat :
                                      u >= 0x90001u && u <= 0x90010u ? &p->btn[u - 0x90001u] : 0;
                if (!f || f->bits || !g.size || (v & 4u && u < 0x90000u)) continue;        /* no relative axes */
                f->at = (uint16_t)(pos[k].bits + i * g.size); f->bits = (uint8_t)g.size; f->id = (uint8_t)g.id;
                f->lo = g.lo;
                f->hi = g.lo >= 0 && g.hi < g.lo ? (int32_t)g.rawhi : g.hi;                /* 0..255 written as one byte */
                if (u >= 0x90000u) p->nbtn++;
            }
            pos[k].bits = (uint16_t)(pos[k].bits + g.size * g.count);
            nuse = range = 0; break; }
        case 0x90: case 0xb0: nuse = range = 0; break;
        }
    }
    p->ok = p->nbtn && ((p->x.bits && p->y.bits) || p->hat.bits);
    return p->ok;
}

static int hidpad_field(const struct hid_field *f, const uint8_t *r, uint32_t n, int32_t *out)
{
    uint32_t v = 0;
    if (!f->bits || (f->id && r[0] != f->id) || f->at + f->bits > n * 8u) return 0;
    for (uint32_t i = 0; i < f->bits; i++) v |= (uint32_t)(r[(f->at + i) >> 3] >> ((f->at + i) & 7u) & 1u) << i;
    *out = f->lo < 0 && f->bits < 32u && v >> (f->bits - 1u) ? (int32_t)(v - (1u << f->bits)) : (int32_t)v;
    return 1;
}
/* 1: the report changed *state (buttons in bits 0-15, PAD_*). Fields that are
   in another report keep their state. */
static int hidpad_read(const struct hidpad *p, const uint8_t *r, uint32_t n, uint32_t *state)
{
    uint32_t s = *state, dir = s & 0xf0000u;
    int32_t v;
    int have = 0;
    if (!n) return 0;
    for (uint32_t i = 0; i < 16; i++)
        if (hidpad_field(&p->btn[i], r, n, &v)) s = v ? s | 1u << i : s & ~(1u << i);
    if (hidpad_field(&p->x, r, n, &v)) {
        int64_t q = ((int64_t)p->x.hi - p->x.lo + 3) / 4;           /* at least 1: some say -1, 0, 1 */
        if (!have++) dir = 0;
        if (v < p->x.lo + q) dir |= PAD_LEFT; else if (v > p->x.hi - q) dir |= PAD_RIGHT;
    }
    if (hidpad_field(&p->y, r, n, &v)) {
        int64_t q = ((int64_t)p->y.hi - p->y.lo + 3) / 4;
        if (!have++) dir = 0;
        if (v < p->y.lo + q) dir |= PAD_UP; else if (v > p->y.hi - q) dir |= PAD_DOWN;
    }
    if (hidpad_field(&p->hat, r, n, &v)) {
        /* eight directions from up, clockwise; four on some */
        int64_t h = (int64_t)v - p->hat.lo;
        if ((int64_t)p->hat.hi - p->hat.lo == 3) h = h >= 0 && h < 4 ? h * 2 : -1;
        if (!have++) dir = 0;
        if (h == 7 || h == 0 || h == 1) dir |= PAD_UP;
        if (h >= 1 && h <= 3) dir |= PAD_RIGHT;
        if (h >= 3 && h <= 5) dir |= PAD_DOWN;
        if (h >= 5 && h <= 7) dir |= PAD_LEFT;
    }
    s = (s & 0xffffu) | dir;
    if (s == *state) return 0;
    *state = s;
    return 1;
}
#endif
