/*
 * memory.h - the A1200's 24-bit address space as seen by the 68EC020.
 * All multi-byte accesses are big-endian, as on the real machine.
 */
#ifndef MEMORY_H
#define MEMORY_H

#include <stdint.h>

struct amiga;

uint8_t  bus_read8 (struct amiga *a, uint32_t addr);
uint16_t bus_read16(struct amiga *a, uint32_t addr);
uint32_t bus_read32(struct amiga *a, uint32_t addr);
void     bus_write8 (struct amiga *a, uint32_t addr, uint8_t  v);
void     bus_write16(struct amiga *a, uint32_t addr, uint16_t v);
void     bus_write32(struct amiga *a, uint32_t addr, uint32_t v);

#endif
