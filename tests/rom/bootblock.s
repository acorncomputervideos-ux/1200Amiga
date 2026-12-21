| bootblock.s - boot block of the test disk (build/testdisk.adf).
| Kickstart's strap module reads the two boot sectors, checks the "DOS"
| tag and checksum, and calls the code at offset 12 with A6 = ExecBase.
| This one takes over the machine: it stores 'BOOT' at $100, turns DMA
| and interrupts off, and paints colour bars by raster line forever.

        .text
        .globl  _start
_start:
        .ascii  "DOS"
        .byte   0
        .long   0                       | checksum, filled in by tools/mkadf
        .long   880                     | root block
boot:
        lea     0xDFF000, %a5
        move.w  #0x7FFF, 0x9A(%a5)      | INTENA: all off
        move.w  #0x7FFF, 0x96(%a5)      | DMACON: all off
        move.l  #0x424F4F54, 0x100      | 'BOOT'
loop:
        moveq   #0, %d0
        move.b  0x6(%a5), %d0           | VHPOSR: beam line (low 8 bits)
        lsl.w   #4, %d0                 | colour $0LL0: bands of red and green
        move.w  %d0, 0x180(%a5)         | COLOR00
        bra.s   loop
