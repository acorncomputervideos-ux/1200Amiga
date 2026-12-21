/*
 * platform.c - Linux host build: runs the same boot sequence as the bare
 * metal image, reading the Kickstart from a file named on the command line.
 */
#define _POSIX_C_SOURCE 200809L
#include "../platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

void kernel_main(void);

static uint8_t *rom_data;
static size_t rom_len;

void plat_init(void) {}
const char *plat_name(void) { return "Linux host"; }
void plat_putc(char c) { if (c != '\r') putchar(c); }

uint64_t plat_ticks(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}
uint64_t plat_tick_hz(void) { return 1000000000u; }

const uint8_t *plat_rom(size_t *size) { *size = rom_len; return rom_data; }

void plat_halt(void) { fflush(stdout); exit(0); }

int main(int argc, char **argv)
{
    if (argc > 1) {
        FILE *f = fopen(argv[1], "rb");
        if (!f) { perror(argv[1]); return 1; }
        rom_data = malloc(1024 * 1024);
        rom_len = fread(rom_data, 1, 1024 * 1024, f);
        fclose(f);
    }
    kernel_main();
    return 0;
}
