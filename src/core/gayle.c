#include "gayle.h"

void gayle_reset(gayle_t *g) { g->id_shift = 0; }

/* $DE1000: writing restarts the ID; each read returns the next ID bit
 * (MSB first) in bit 7. */
static int is_id_reg(uint32_t addr) { return (addr & 0xFFF000) == 0xDE1000; }

uint8_t gayle_read8(gayle_t *g, uint32_t addr)
{
    if (is_id_reg(addr)) {
        uint8_t bit = (uint8_t)((GAYLE_ID << g->id_shift) & 0x80);
        g->id_shift = (uint8_t)((g->id_shift + 1) & 7);
        return bit;
    }
    /* IDE task file ($DA0000-$DA3FFF): with no drive attached the bus floats
     * high, so status reads $FF (BSY and DRDY both set), which is how
     * scsi.device tells "no drive" from "drive still spinning up". */
    if ((addr & 0xFFC000) == 0xDA0000) return 0xFF;
    /* Gayle status, interrupt and config registers: nothing pending. */
    return 0;
}

void gayle_write8(gayle_t *g, uint32_t addr, uint8_t v)
{
    (void)v;
    if (is_id_reg(addr)) g->id_shift = 0;
}
