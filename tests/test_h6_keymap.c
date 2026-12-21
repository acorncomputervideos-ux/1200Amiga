/* Terminal bytes -> USB key codes for the THEA1200's serial keyboard
 * (machine/arm/h6_keymap.h).
 * SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>
#include "h6_keymap.h"

static int bad;
static void expect(const char *what, const char *bytes, int n, int timeout, int keys, int mods, int usage)
{
    struct h6_keymap m = { 0 };
    uint8_t mo = 0xff, us = 0xff, a, b;
    int got = 0;
    for (int i = 0; i < n; i++) if (h6_key(&m, (uint8_t)bytes[i], &a, &b)) { got++; mo = a; us = b; }
    if (timeout && h6_key(&m, -1, &a, &b)) { got++; mo = a; us = b; }
    if (got != keys || (keys && (mo != mods || us != usage)) || m.n) {
        printf("%s: %d key(s), mods %02x usage %02x, %d byte(s) left\n", what, got, mo, us, m.n);
        bad = 1;
    }
}
int main(void)
{
    expect("a", "a", 1, 0, 1, 0, 0x04);
    expect("Z", "Z", 1, 0, 1, 2, 0x1d);
    expect("0", "0", 1, 0, 1, 0, 0x27);
    expect(")", ")", 1, 0, 1, 2, 0x27);
    expect("!", "!", 1, 0, 1, 2, 0x1e);
    expect("/", "/", 1, 0, 1, 0, 0x38);
    expect(":", ":", 1, 0, 1, 2, 0x33);
    expect("\\", "\\", 1, 0, 1, 0, 0x31);
    expect("Enter", "\r", 1, 0, 1, 0, 0x28);
    expect("Backspace", "\x7f", 1, 0, 1, 0, 0x2a);
    expect("Ctrl-C", "\x03", 1, 0, 1, 1, 0x06);
    expect("Tab", "\t", 1, 0, 1, 0, 0x2b);
    expect("Esc alone", "\x1b", 1, 1, 1, 0, 0x29);
    expect("Alt-x", "\x1bx", 2, 0, 1, 4, 0x1b);
    expect("Up", "\x1b[A", 3, 0, 1, 0, 0x52);
    expect("Left (application mode)", "\x1bOD", 3, 0, 1, 0, 0x50);
    expect("F1", "\x1bOP", 3, 0, 1, 0, 0x3a);
    expect("F5", "\x1b[15~", 5, 0, 1, 0, 0x3e);
    expect("F10", "\x1b[21~", 5, 0, 1, 0, 0x43);
    expect("F11", "\x1b[23~", 5, 0, 1, 0, 0x44);
    expect("F12", "\x1b[24~", 5, 0, 1, 0, 0x45);
    expect("Delete", "\x1b[3~", 4, 0, 1, 0, 0x4c);
    expect("unknown sequence", "\x1b[99~", 5, 0, 0, 0, 0);
    expect("cut off sequence", "\x1b[2", 3, 1, 0, 0, 0);
    expect("too long sequence", "\x1b[1;2;3;4;5;6;7;8~", 18, 0, 0, 0, 0);
    puts(bad ? "FAILED" : "ok");
    return bad;
}
