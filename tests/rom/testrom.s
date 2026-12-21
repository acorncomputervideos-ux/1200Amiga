| testrom.s - a tiny "Kickstart" for the CPU tests (GNU as, MIT syntax).
| Build: make -C tests/rom   (needs m68k-linux-gnu binutils; the output
| testrom.inc is checked in so the tests build without them).
|
| Results land in chip RAM:
|   $1000 VERTB count   $1004 CIA-A timer count   $1008 main loop count
|   $100C 1 if an FPU instruction trapped as line-F (68EC020 has no FPU)
|   $1010 $C0DE once setup ran with the overlay off and RESET re-enabled it
|   $1017 highest horizontal beam position seen in VHPOSR

        .text
        .globl  _start
_start:
        .word   0x1114          | same layout as a real Kickstart: bogus SSP,
        .word   0x4EF9          | then "jmp start.l", whose operand doubles
        .long   start           | as the reset PC at offset 4
        .word   0x0000, 0xFFFF
        .word   40, 68          | version 40.68

start:
        lea     0xDFF000, %a6
        move.w  #0x7FFF, 0x9A(%a6)      | INTENA: all off
        move.w  #0x7FFF, 0x9C(%a6)      | INTREQ: clear all
        move.b  #3, 0xBFE201            | CIA-A DDRA: OVL and LED are outputs
        move.b  #2, 0xBFE001            | OVL low: chip RAM appears at $0
        move.l  #0x80000, %sp

        | RESET pulses the chips: the overlay must come back.
        move.l  #0x5555AAAA, 0x0
        reset
        cmp.l   #0x5555AAAA, 0x0        | reads ROM again (overlay on)?
        beq     fail
        move.b  #3, 0xBFE201
        move.b  #2, 0xBFE001
        cmp.l   #0x5555AAAA, 0x0        | chip RAM again?
        bne     fail
        move.w  #0xC0DE, 0x1012

        clr.l   0x1000
        clr.l   0x1004
        clr.l   0x1008
        clr.l   0x100C
        clr.l   0x1014
        move.l  #linef, 0x2C            | vector 11: line-F emulator
        move.l  #vbl,   0x6C            | level 3 autovector
        move.l  #ciaint, 0x68           | level 2 autovector

        fmove.l #1, %fp0                | no FPU: must trap to line-F

        | CIA-A timer A: continuous, 7093 E clocks (~100 Hz)
        move.b  #0x81, 0xBFED01         | ICR: enable TA
        move.b  #0xB5, 0xBFE401         | TALO
        move.b  #0x1B, 0xBFE501         | TAHI
        move.b  #0x11, 0xBFEE01         | CRA: start, force load
        move.w  #0xC028, 0x9A(%a6)      | INTENA: master, VERTB, PORTS
        move.w  #0x2000, %sr            | supervisor, interrupt mask 0
loop:
        addq.l  #1, 0x1008
        move.b  0xDFF007, %d0           | VHPOSR low byte: H position
        cmp.b   0x1017, %d0
        bls.s   loop
        move.b  %d0, 0x1017             | new maximum
        bra.s   loop

fail:
        move.w  #0x0BAD, 0x1012
        bra.s   fail

vbl:
        move.w  #0x0020, 0x9C(%a6)      | acknowledge VERTB
        addq.l  #1, 0x1000
        move.w  0x1002, 0x180(%a6)      | COLOR00 = frame count
        rte

ciaint:
        tst.b   0xBFED01                | reading ICR acknowledges the CIA
        move.w  #0x0008, 0x9C(%a6)      | then clear PORTS in Paula
        addq.l  #1, 0x1004
        rte

linef:
        move.l  #1, 0x100C
        addq.l  #8, 2(%sp)              | skip the 8-byte fmove.l #imm
        rte
