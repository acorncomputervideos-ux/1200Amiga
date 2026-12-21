/*
 * rom.h - Kickstart image validation.
 * Kickstart ROMs are copyrighted: users supply their own image (for example
 * from Amiga Forever, or a dump of a ROM they own).
 */
#ifndef ROM_H
#define ROM_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    ROM_OK,
    ROM_BAD_SIZE,
    ROM_BAD_CHECKSUM,
    ROM_ENCRYPTED,      /* Cloanto "AMIROMTYPE1" image: needs rom.key */
} rom_status_t;

typedef struct rom_info {
    uint32_t size;
    uint16_t version, revision;   /* exec version, e.g. 40.68 */
    uint32_t initial_ssp, initial_pc;
    const char *name;
} rom_info_t;

rom_status_t rom_check(const uint8_t *data, size_t size, rom_info_t *info);
uint32_t     rom_checksum(const uint8_t *data, size_t size);
const char  *rom_status_str(rom_status_t s);

#endif
