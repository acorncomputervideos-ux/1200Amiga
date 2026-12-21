/*
 * mkadf.c - writes an 880 KB ADF whose boot block is tests/rom/bootblock.s,
 * with the boot-block checksum Kickstart checks. The rest of the disk is
 * empty: the boot block takes over the machine and never uses DOS.
 *
 *   mkadf out.adf
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../tests/rom/bootblock.inc"

int main(int argc, char **argv)
{
    static uint8_t adf[901120];
    memcpy(adf, bootblock, sizeof bootblock);

    /* Sum of the boot block's 256 longs with end-around carry must be ~0. */
    uint32_t sum = 0;
    for (int i = 0; i < 1024; i += 4) {
        uint32_t v = (uint32_t)adf[i] << 24 | adf[i + 1] << 16 | adf[i + 2] << 8 | adf[i + 3];
        uint32_t prev = sum;
        sum += v;
        if (sum < prev) sum++;
    }
    uint32_t ck = ~sum;
    adf[4] = (uint8_t)(ck >> 24); adf[5] = (uint8_t)(ck >> 16);
    adf[6] = (uint8_t)(ck >> 8);  adf[7] = (uint8_t)ck;

    FILE *f = fopen(argc > 1 ? argv[1] : "testdisk.adf", "wb");
    if (!f || fwrite(adf, 1, sizeof adf, f) != sizeof adf) { perror("write"); return 1; }
    fclose(f);
    return 0;
}
