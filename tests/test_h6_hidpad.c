/* Joystick and gamepad reports as the THEA1200 kernel reads them
 * (machine/arm/h6_hidpad.h). Written for this test after common layouts; not
 * dumps of real devices.
 * SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>
#include "h6_hidpad.h"

static int bad;
static struct hidpad p;
static uint32_t st;
#define PARSE(what, d, want) do { st = 0; if (hidpad_parse(&p, d, sizeof d) != want) { printf("%s: parse is not %d\n", what, want); bad = 1; } } while (0)
#define SAY(what, want, ...) do { const uint8_t r[] = { __VA_ARGS__ }; hidpad_read(&p, r, sizeof r, &st); \
    if (st != (uint32_t)(want)) { printf("%s: %05x, not %05x\n", what, st, (unsigned)(want)); bad = 1; } } while (0)

/* the cheap digital USB pad: five axis bytes (X and Y among them), a hat
   nibble that stays 15, buttons; 255 written as a two byte number */
static const uint8_t cheap[] = {
    0x05, 1, 0x09, 4, 0xa1, 1, 0xa1, 2, 0x75, 8, 0x95, 5, 0x15, 0, 0x26, 0xff, 0, 0x35, 0, 0x46, 0xff, 0,
    0x09, 0x30, 0x09, 0x30, 0x09, 0x30, 0x09, 0x30, 0x09, 0x31, 0x81, 2,
    0x75, 4, 0x95, 1, 0x25, 7, 0x46, 0x3b, 1, 0x65, 0x14, 0x09, 0x39, 0x81, 0x42,
    0x65, 0, 0x75, 1, 0x95, 12, 0x25, 1, 0x45, 1, 0x05, 9, 0x19, 1, 0x29, 12, 0x81, 2, 0xc0, 0xc0 };
/* X, Y as one byte each with "255" in one byte (really -1), four buttons, padding */
static const uint8_t sloppy[] = {
    0x05, 1, 0x09, 4, 0xa1, 1, 0x15, 0, 0x25, 0xff, 0x75, 8, 0x95, 2, 0x09, 0x30, 0x09, 0x31, 0x81, 2,
    0x05, 9, 0x19, 1, 0x29, 4, 0x25, 1, 0x75, 1, 0x95, 4, 0x81, 2, 0x95, 4, 0x81, 3, 0xc0 };
/* signed 16 bit axes, hat 1..8, report ID 3, and a keyboard-ish report 1 before it */
static const uint8_t ids[] = {
    0x05, 1, 0x09, 6, 0xa1, 1, 0x85, 1, 0x05, 7, 0x19, 0, 0x29, 0x65, 0x15, 0, 0x25, 0x65, 0x75, 8, 0x95, 6, 0x81, 0, 0xc0,
    0x05, 1, 0x09, 5, 0xa1, 1, 0x85, 3, 0x05, 9, 0x19, 1, 0x29, 10, 0x15, 0, 0x25, 1, 0x75, 1, 0x95, 10, 0x81, 2,
    0x95, 6, 0x81, 3, 0x05, 1, 0x09, 1, 0xa1, 0, 0x09, 0x30, 0x09, 0x31, 0x16, 0, 0x80, 0x26, 0xff, 0x7f, 0x75, 16, 0x95, 2, 0x81, 2, 0xc0,
    0x09, 0x39, 0x15, 1, 0x25, 8, 0x75, 4, 0x95, 1, 0x81, 0x42, 0xc0 };
/* stick of -1, 0, 1 in two bits each, one button */
static const uint8_t small[] = {
    0x05, 1, 0x09, 4, 0xa1, 1, 0x09, 0x30, 0x09, 0x31, 0x15, 0xff, 0x25, 1, 0x75, 2, 0x95, 2, 0x81, 2,
    0x05, 9, 0x09, 1, 0x15, 0, 0x75, 1, 0x95, 1, 0x81, 2, 0x95, 3, 0x81, 3, 0xc0 };
static const uint8_t mouse[] = {
    0x05, 1, 0x09, 2, 0xa1, 1, 0x09, 1, 0xa1, 0, 0x05, 9, 0x19, 1, 0x29, 3, 0x15, 0, 0x25, 1, 0x95, 3, 0x75, 1, 0x81, 2, 0x95, 1, 0x75, 5, 0x81, 1,
    0x05, 1, 0x09, 0x30, 0x09, 0x31, 0x15, 0x81, 0x25, 0x7f, 0x75, 8, 0x95, 2, 0x81, 6, 0xc0, 0xc0 };

int main(void)
{
    PARSE("five axes", cheap, 1);
    /* X is declared four times: the first counts */
    SAY("at rest", 0, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x0f, 0);
    SAY("left", PAD_LEFT, 0, 0x7f, 0x7f, 0x7f, 0x7f, 0x0f, 0);
    SAY("right and down", PAD_RIGHT | PAD_DOWN, 0xff, 0x7f, 0x7f, 0x7f, 0xff, 0x0f, 0);
    SAY("up and button 1", PAD_UP | 1, 0x7f, 0x7f, 0x7f, 0x7f, 0, 0x1f, 0);
    SAY("button 5", 1 << 4, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x0f, 1);
    SAY("hat up", PAD_UP, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x00, 0);
    SAY("hat left and up", PAD_UP | PAD_LEFT, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x07, 0);
    PARSE("255 in one byte", sloppy, 1);
    SAY("at rest", 0, 0x80, 0x80, 0);
    SAY("right, up, button 4", PAD_RIGHT | PAD_UP | 8, 0xff, 0, 8);
    SAY("a little off the middle", 0, 0x90, 0x70, 0);
    PARSE("report IDs", ids, 1);
    SAY("at rest", 0, 3, 0, 0, 0, 0, 0, 0, 0);
    SAY("left, button 10", PAD_LEFT | 1 << 9, 3, 0, 2, 0, 0x80, 0, 0, 0);
    SAY("another report", PAD_LEFT | 1 << 9, 1, 4, 5, 6, 7, 8, 9);
    SAY("hat down and right", PAD_DOWN | PAD_RIGHT, 3, 0, 0, 0, 0, 0, 0, 4);
    SAY("cut short", PAD_DOWN | PAD_RIGHT, 3);
    PARSE("two bits an axis", small, 1);
    SAY("left and down", PAD_LEFT | PAD_DOWN, 0x07);
    SAY("right, up, button", PAD_RIGHT | PAD_UP | 1, 0x1d);
    PARSE("a mouse", mouse, 0);
    /* cut off or broken descriptors: no crash, nothing read outside */
    for (uint32_t n = 0; n < sizeof ids; n++) hidpad_parse(&p, ids, n);
    for (uint32_t s = 1, i = 0; i < 200000; i++) {
        uint8_t d[sizeof cheap], r[8];
        memcpy(d, cheap, sizeof d);
        for (int k = 0; k < 4; k++) { s = s * 1103515245u + 12345u; d[(s >> 8) % sizeof d] = (uint8_t)(s >> 16); }
        if (hidpad_parse(&p, d, sizeof d)) { for (int k = 0; k < 8; k++) r[k] = (uint8_t)(s >> k); hidpad_read(&p, r, 1 + s % 8, &st); }
    }
    puts(bad ? "FAILED" : "ok");
    return bad;
}
