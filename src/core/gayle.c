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
    /* IDE status register ($DA2000 + 7*4): 0 = no drive answering, not busy. */
    return 0;
}

void gayle_write8(gayle_t *g, uint32_t addr, uint8_t v)
{
    (void)v;
    if (is_id_reg(addr)) g->id_shift = 0;
}
