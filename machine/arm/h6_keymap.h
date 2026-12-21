/* h6_keymap.h - bytes from a terminal -> USB key codes (h6_input.c, and
 * tests/test_h6_keymap.c on the PC).
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef H6_KEYMAP_H
#define H6_KEYMAP_H
#include <stdint.h>

struct h6_keymap { uint8_t n, seq[8]; };      /* an escape sequence so far */

static int h6_key_plain(int c, uint8_t *mods, uint8_t *usage)
{
    /* US keyboard: usage 0x2d-0x38 without and with shift */
    static const char low[] = "-=[]\\#;'`,./", high[] = "_+{}|~:\"~<>?";
    static const char digits[] = "!@#$%^&*()";
    *mods = 0;
    if (c >= 'a' && c <= 'z') { *usage = (uint8_t)(4 + c - 'a'); return 1; }
    if (c >= 'A' && c <= 'Z') { *usage = (uint8_t)(4 + c - 'A'); *mods = 2; return 1; }
    if (c >= '1' && c <= '9') { *usage = (uint8_t)(0x1e + c - '1'); return 1; }
    if (c == '0')  { *usage = 0x27; return 1; }
    if (c == '\r' || c == '\n') { *usage = 0x28; return 1; }
    if (c == 0x1b) { *usage = 0x29; return 1; }
    if (c == 8 || c == 127) { *usage = 0x2a; return 1; }
    if (c == '\t') { *usage = 0x2b; return 1; }
    if (c == ' ')  { *usage = 0x2c; return 1; }
    if (c >= 1 && c <= 26) { *usage = (uint8_t)(4 + c - 1); *mods = 1; return 1; }   /* Ctrl + letter */
    for (unsigned i = 0; i < 10; i++) if (c == digits[i]) { *usage = (uint8_t)(0x1e + i); *mods = 2; return 1; }
    for (unsigned i = 0; i < 12; i++) {
        if (i == 5) continue;                           /* 0x32: only on ISO keyboards */
        if (c == low[i])  { *usage = (uint8_t)(0x2d + i); return 1; }
        if (c == high[i]) { *usage = (uint8_t)(0x2d + i); *mods = 2; return 1; }
    }
    return 0;
}

/* One byte, or -1 when none came for a while. 1: a key is complete. */
static int h6_key(struct h6_keymap *m, int c, uint8_t *mods, uint8_t *usage)
{
    if (c < 0) {
        if (!m->n) return 0;
        int alone = m->n == 1;
        m->n = 0;
        return alone ? h6_key_plain(0x1b, mods, usage) : 0;
    }
    if (!m->n) {
        if (c != 0x1b) return h6_key_plain(c, mods, usage);
        m->seq[m->n++] = 0x1b;
        return 0;
    }
    if (m->n == 1 && c != '[' && c != 'O') {            /* Alt + key */
        m->n = 0;
        if (!h6_key_plain(c, mods, usage)) return 0;
        *mods |= 4;
        return 1;
    }
    if (m->n < sizeof m->seq) m->seq[m->n++] = (uint8_t)c;
    if (m->n == 2 || c < 0x40 || c > 0x7e) return 0;    /* not the last byte yet */
    unsigned num = 0;
    for (unsigned i = 2; i < m->n && m->seq[i] >= '0' && m->seq[i] <= '9'; i++) num = num * 10 + m->seq[i] - '0';
    m->n = 0;
    *mods = 0;
    switch (c) {
    case 'A': *usage = 0x52; return 1;
    case 'B': *usage = 0x51; return 1;
    case 'C': *usage = 0x4f; return 1;
    case 'D': *usage = 0x50; return 1;
    case 'P': case 'Q': case 'R': case 'S': *usage = (uint8_t)(0x3a + c - 'P'); return 1;   /* F1-F4 */
    case '~':
        if (num == 2) { *usage = 0x49; return 1; }                                          /* Insert: Help */
        if (num == 3) { *usage = 0x4c; return 1; }                                          /* Delete */
        if (num >= 11 && num <= 15) { *usage = (uint8_t)(0x3a + num - 11); return 1; }      /* F1-F5 */
        if (num >= 17 && num <= 21) { *usage = (uint8_t)(0x3f + num - 17); return 1; }      /* F6-F10 */
        if (num == 23 || num == 24) { *usage = (uint8_t)(0x44 + num - 23); return 1; }      /* F11, F12 */
    }
    return 0;
}
#endif
