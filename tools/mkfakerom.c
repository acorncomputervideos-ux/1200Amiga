/*
 * mkfakerom.c - writes a 512 KB file that passes the Kickstart checks
 * (valid checksum, A1200-style reset vectors) but contains no code.
 * Used to test the boot path without a real, copyrighted Kickstart.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../src/core/rom.h"

void plat_putc(char c) { (void)c; }

int main(int argc, char **argv)
{
    static uint8_t rom[512 * 1024];
    const uint8_t hdr[16] = {0x11,0x14,0x4E,0xF9, 0x00,0xF8,0x00,0xD2,
                             0,0,0xFF,0xFF, 0,40, 0,68};
    memcpy(rom, hdr, sizeof hdr);
    uint32_t fix = ~rom_checksum(rom, sizeof rom);
    size_t at = sizeof rom - 24;
    rom[at] = fix >> 24; rom[at+1] = fix >> 16; rom[at+2] = fix >> 8; rom[at+3] = (uint8_t)fix;

    FILE *f = fopen(argc > 1 ? argv[1] : "fake.rom", "wb");
    if (!f || fwrite(rom, 1, sizeof rom, f) != sizeof rom) { perror("write"); return 1; }
    fclose(f);
    return 0;
}
