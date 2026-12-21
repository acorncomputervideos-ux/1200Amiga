/*
 * platform.c - Linux host build: runs the same boot sequence as the bare
 * metal image, reading the Kickstart from a file named on the command line.
 */
#define _POSIX_C_SOURCE 200809L
#include "../platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void kernel_main(void);

static uint8_t *rom_data, *ext_data;
static size_t rom_len, ext_len;
static const char *screenshot;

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
const uint8_t *plat_ext_rom(size_t *size) { *size = ext_len; return ext_data; }

/* With -s FILE, the last frame is saved as a PPM image (lines doubled). */
void plat_present(const uint32_t *fb, int w, int h)
{
    if (!screenshot) return;
    FILE *f = fopen(screenshot, "wb");
    if (!f) { perror(screenshot); return; }
    fprintf(f, "P6 %d %d 255\n", w, h * 2);
    for (int y = 0; y < h * 2; y++)
        for (int x = 0; x < w; x++) {
            uint32_t p = fb[(y / 2) * w + x];
            fputc((int)(p >> 16) & 0xFF, f); fputc((int)(p >> 8) & 0xFF, f); fputc((int)p & 0xFF, f);
        }
    fclose(f);
}

static uint8_t *load(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    uint8_t *d = malloc(1024 * 1024);
    *len = fread(d, 1, 1024 * 1024, f);
    fclose(f);
    return d;
}

void plat_halt(void) { fflush(stdout); exit(0); }

/* amiga1200 [-s screenshot.ppm] [kickstart.rom [extended.rom]] */
int main(int argc, char **argv)
{
    int i = 1;
    if (i + 1 < argc && strcmp(argv[i], "-s") == 0) { screenshot = argv[i + 1]; i += 2; }
    if (i < argc) rom_data = load(argv[i++], &rom_len);
    if (i < argc) ext_data = load(argv[i++], &ext_len);
    kernel_main();
    return 0;
}
