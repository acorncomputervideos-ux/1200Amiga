/*
 * keyboard.h - the Amiga keyboard, as the computer sees it: raw key codes
 * sent one at a time through CIA-A's serial port.
 *
 * Each code is 7 bits plus bit 7 set for a release. On the wire it is
 * rotated left one bit and inverted; the CIA's shift register (SDR) gets
 * it and raises the SP interrupt. The keyboard then waits for the
 * handshake - the computer pulsing KDAT low by switching the serial port
 * to output (CRA bit 6) - before it sends the next code.
 */
#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <stdbool.h>
#include <stdint.h>

struct amiga;

/* Raw key codes (US layout positions). */
#define KEY_BACKSPACE 0x41
#define KEY_TAB       0x42
#define KEY_RETURN    0x44
#define KEY_ESC       0x45
#define KEY_DEL       0x46
#define KEY_UP        0x4C
#define KEY_DOWN      0x4D
#define KEY_RIGHT     0x4E
#define KEY_LEFT      0x4F
#define KEY_F1        0x50      /* F1-F10: 0x50-0x59 */
#define KEY_HELP      0x5F
#define KEY_LSHIFT    0x60
#define KEY_RSHIFT    0x61
#define KEY_CAPS      0x62
#define KEY_CTRL      0x63
#define KEY_LALT      0x64
#define KEY_RALT      0x65
#define KEY_LAMIGA    0x66
#define KEY_RAMIGA    0x67
#define KEY_RELEASE   0x80

/* Codes the keyboard itself sends. */
#define KBD_RESET_WARNING 0x78
#define KBD_LOST_SYNC     0xF9
#define KBD_OVERFLOW      0xFA
#define KBD_POWERUP_START 0xFD
#define KBD_POWERUP_END   0xFE

#define KBD_QUEUE 64

typedef struct keyboard {
    uint8_t  queue[KBD_QUEUE];  /* codes waiting to be sent            */
    uint8_t  head, count;
    bool     overflow;          /* send KBD_OVERFLOW when there's room  */
    bool     waiting;           /* sent a code, waiting for handshake   */
    uint8_t  last;              /* the code on the wire (for resending) */
    uint32_t lines;             /* lines since sending / since the ack  */
    bool     caps;              /* Caps Lock latched (its LED is on)    */
    uint8_t  down[16];          /* bitmap of keys held                  */
    bool     reset_request;     /* Ctrl-Amiga-Amiga: reset the machine  */
} keyboard_t;

/* Power on: the keyboard announces itself with $FD ... $FE. */
void keyboard_init(keyboard_t *k);
/* A key went down or up (raw code 0x00-0x67). Caps Lock toggles. */
void keyboard_key(struct amiga *a, uint8_t code, bool down);
/* CIA-A CRA was written: bit 6 high then low is the computer's handshake. */
void keyboard_cra_written(struct amiga *a, uint8_t old_cra, uint8_t new_cra);
/* USB HID keyboard usage (page 7) to Amiga raw code, or -1 if the Amiga
 * has no such key (F11, F12, Print Screen...). Positions follow the US
 * layout, so the same physical key gives the same code on any layout;
 * the two ISO keys map to the Amiga's international keys. */
int  keyboard_from_hid(uint8_t usage);
/* One raster line: send the next code when the last was acknowledged. */
void keyboard_run_line(struct amiga *a);

#endif
