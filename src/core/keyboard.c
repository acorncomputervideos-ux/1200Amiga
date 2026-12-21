/*
 * keyboard.c - key codes over CIA-A's serial port, with the handshake.
 *
 * Timing (Hardware Reference Manual, keyboard chapter): the computer must
 * handshake within 143 ms or the keyboard decides it has lost sync, sends
 * $F9 and then the code again.
 * Between codes it leaves a short gap. All in raster lines (64 us).
 */
#include "keyboard.h"

#include "amiga.h"
#include "cia.h"

#include <string.h>

#define GAP_LINES      2u      /* after a handshake, before the next  */
#define TIMEOUT_LINES  2234u   /* 143 ms without a handshake           */

static void push(keyboard_t *k, uint8_t code)
{
    if (k->count == KBD_QUEUE) { k->overflow = true; return; }
    k->queue[(k->head + k->count) % KBD_QUEUE] = code;
    k->count++;
}

void keyboard_init(keyboard_t *k)
{
    memset(k, 0, sizeof *k);
    k->lines = GAP_LINES;
    push(k, KBD_POWERUP_START);
    push(k, KBD_POWERUP_END);
}

static bool held(const keyboard_t *k, uint8_t code) { return k->down[code >> 3] & (1u << (code & 7)); }

void keyboard_key(amiga_t *a, uint8_t code, bool down)
{
    keyboard_t *k = &a->kbd;
    code &= 0x7F;
    if (code > KEY_RAMIGA) return;
    if (code == KEY_CAPS) {
        /* Caps Lock sends "down" when it latches and "up" when it unlatches. */
        if (!down) return;
        k->caps = !k->caps;
        push(k, (uint8_t)(KEY_CAPS | (k->caps ? 0 : KEY_RELEASE)));
        return;
    }
    if (held(k, code) == down) return;        /* no auto-repeat on the wire */
    if (down) k->down[code >> 3] |= (uint8_t)(1u << (code & 7));
    else      k->down[code >> 3] &= (uint8_t)~(1u << (code & 7));

    if (down && held(k, KEY_CTRL) && held(k, KEY_LAMIGA) && held(k, KEY_RAMIGA)) {
        k->reset_request = true;              /* the machine resets; nothing is sent */
        return;
    }
    push(k, (uint8_t)(code | (down ? 0 : KEY_RELEASE)));
}

/* The handshake: the computer switches the serial port to output, which
 * pulls KDAT low, and back. The keyboard sees the pulse start, and sends
 * nothing more until KDAT is released. */
void keyboard_cra_written(amiga_t *a, uint8_t old_cra, uint8_t new_cra)
{
    keyboard_t *k = &a->kbd;
    if (!(old_cra & 0x40) && (new_cra & 0x40) && k->waiting) {
        k->waiting = false;
        k->lines = 0;
    }
    if ((old_cra & 0x40) && !(new_cra & 0x40)) k->lines = 0;   /* released */
}

static void send(amiga_t *a, uint8_t code)
{
    keyboard_t *k = &a->kbd;
    k->last = code;
    k->waiting = true;
    k->lines = 0;
    /* Bits 6-0 then the up/down bit, active low. */
    cia_serial_in(&a->cia_a, (uint8_t)~(code << 1 | code >> 7));
}

void keyboard_run_line(amiga_t *a)
{
    keyboard_t *k = &a->kbd;
    k->lines++;
    if (k->waiting) {
        if (k->lines >= TIMEOUT_LINES) {      /* lost sync: say so, then repeat */
            uint8_t again = k->last;
            send(a, KBD_LOST_SYNC);
            if (again != KBD_LOST_SYNC) {     /* resend the code after $F9 */
                if (k->count == KBD_QUEUE) k->overflow = true;
                else {
                    k->head = (uint8_t)((k->head + KBD_QUEUE - 1) % KBD_QUEUE);
                    k->queue[k->head] = again;
                    k->count++;
                }
            }
        }
        return;
    }
    if (k->lines < GAP_LINES || (a->cia_a.cra & 0x40)) return;   /* KDAT still held low */
    if (k->overflow && k->count < KBD_QUEUE) { k->overflow = false; send(a, KBD_OVERFLOW); return; }
    if (!k->count) return;
    uint8_t code = k->queue[k->head];
    k->head = (uint8_t)((k->head + 1) % KBD_QUEUE);
    k->count--;
    send(a, code);
}

int keyboard_from_hid(uint8_t usage)
{
    /* 0xFF = no Amiga key. Usages 0x04-0x67. */
    static const uint8_t map[0x68] = {
        [0x04] = 0x20, [0x05] = 0x35, [0x06] = 0x33, [0x07] = 0x22,   /* a b c d */
        [0x08] = 0x12, [0x09] = 0x23, [0x0A] = 0x24, [0x0B] = 0x25,   /* e f g h */
        [0x0C] = 0x17, [0x0D] = 0x26, [0x0E] = 0x27, [0x0F] = 0x28,   /* i j k l */
        [0x10] = 0x37, [0x11] = 0x36, [0x12] = 0x18, [0x13] = 0x19,   /* m n o p */
        [0x14] = 0x10, [0x15] = 0x13, [0x16] = 0x21, [0x17] = 0x14,   /* q r s t */
        [0x18] = 0x16, [0x19] = 0x34, [0x1A] = 0x11, [0x1B] = 0x32,   /* u v w x */
        [0x1C] = 0x15, [0x1D] = 0x31,                                 /* y z     */
        [0x1E] = 0x01, [0x1F] = 0x02, [0x20] = 0x03, [0x21] = 0x04,   /* 1-4     */
        [0x22] = 0x05, [0x23] = 0x06, [0x24] = 0x07, [0x25] = 0x08,   /* 5-8     */
        [0x26] = 0x09, [0x27] = 0x0A,                                 /* 9 0     */
        [0x28] = KEY_RETURN, [0x29] = KEY_ESC, [0x2A] = KEY_BACKSPACE,
        [0x2B] = KEY_TAB, [0x2C] = 0x40,                              /* space   */
        [0x2D] = 0x0B, [0x2E] = 0x0C, [0x2F] = 0x1A, [0x30] = 0x1B,   /* - = [ ] */
        [0x31] = 0x0D, [0x32] = 0x2B, [0x33] = 0x29, [0x34] = 0x2A,   /* \ ISO# ; ' */
        [0x35] = 0x00, [0x36] = 0x38, [0x37] = 0x39, [0x38] = 0x3A,   /* ` , . /  */
        [0x39] = KEY_CAPS,
        [0x3A] = 0x50, [0x3B] = 0x51, [0x3C] = 0x52, [0x3D] = 0x53,   /* F1-F4   */
        [0x3E] = 0x54, [0x3F] = 0x55, [0x40] = 0x56, [0x41] = 0x57,   /* F5-F8   */
        [0x42] = 0x58, [0x43] = 0x59,                                 /* F9 F10  */
        [0x4C] = KEY_DEL,
        [0x4F] = KEY_RIGHT, [0x50] = KEY_LEFT, [0x51] = KEY_DOWN, [0x52] = KEY_UP,
        [0x54] = 0x5C, [0x55] = 0x5D, [0x56] = 0x4A, [0x57] = 0x5E,   /* keypad / * - + */
        [0x58] = 0x43,                                                /* keypad Enter */
        [0x59] = 0x1D, [0x5A] = 0x1E, [0x5B] = 0x1F, [0x5C] = 0x2D,   /* keypad 1-4 */
        [0x5D] = 0x2E, [0x5E] = 0x2F, [0x5F] = 0x3D, [0x60] = 0x3E,   /* keypad 5-8 */
        [0x61] = 0x3F, [0x62] = 0x0F, [0x63] = 0x3C,                  /* keypad 9 0 . */
        [0x64] = 0x30,                                                /* ISO \ (left of Z) */
    };
    switch (usage) {
    case 0xE0: case 0xE4: return KEY_CTRL;                /* one Ctrl on the Amiga */
    case 0xE1: return KEY_LSHIFT;
    case 0xE5: return KEY_RSHIFT;
    case 0xE2: return KEY_LALT;
    case 0xE6: return KEY_RALT;
    case 0xE3: return KEY_LAMIGA;                         /* left GUI ("Windows") */
    case 0xE7: return KEY_RAMIGA;
    case 0x75: return KEY_HELP;                           /* HID "Help" */
    }
    if (usage < 0x04 || usage >= 0x68) return -1;
    uint8_t code = map[usage];
    /* Unlisted entries are 0, which is also the ` key: only 0x35 is real. */
    if (code == 0 && usage != 0x35) return -1;
    return code;
}
