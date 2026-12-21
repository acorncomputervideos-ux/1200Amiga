/*
 * gayle.h - Gayle gate array (A1200 IDE, PCMCIA, ID register).
 * For now this only answers the ID probe Kickstart makes at boot, and
 * reports "no IDE drive, no PCMCIA card".
 */
#ifndef GAYLE_H
#define GAYLE_H

#include <stdint.h>

#define GAYLE_ID 0xD0

typedef struct gayle {
    uint8_t id_shift;    /* bits of GAYLE_ID still to be read out */
} gayle_t;

void    gayle_reset(gayle_t *g);
uint8_t gayle_read8(gayle_t *g, uint32_t addr);
void    gayle_write8(gayle_t *g, uint32_t addr, uint8_t v);

#endif
