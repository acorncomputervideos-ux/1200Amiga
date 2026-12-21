/*
 * mk1200pack - build a "1200PACK" container: the initrd that 1200Amiga is
 * handed at boot (by QEMU's -initrd, or by kexec --initrd on the device).
 *
 *   mk1200pack out.pack kick=kick.rom [ext=ext.rom] [adf=disk.adf]
 *
 * Layout (all multi-byte fields little-endian, matching the AArch64 host):
 *   off  0  char   magic[8] = "1200PACK"
 *   off  8  u32    version  = 1
 *   off 12  u32    kick_off, kick_len
 *   off 20  u32    ext_off,  ext_len
 *   off 28  u32    adf_off,  adf_len
 *   off 36  payloads, in the order kick, ext, adf
 *
 * A length of 0 means "absent". src/platform/common/aarch64.c parses this.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HDR 36

static long slurp(const char *path, unsigned char **out)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc(n ? n : 1);
    if (fread(b, 1, n, f) != (size_t)n) { perror(path); exit(1); }
    fclose(f);
    *out = b;
    return n;
}

static void put32(unsigned char *p, unsigned v)
{ p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s out.pack kick=FILE [ext=FILE] [adf=FILE]\n", argv[0]);
        return 2;
    }
    const char *kick = 0, *ext = 0, *adf = 0;
    for (int i = 2; i < argc; i++) {
        if (!strncmp(argv[i], "kick=", 5)) kick = argv[i] + 5;
        else if (!strncmp(argv[i], "ext=", 4)) ext = argv[i] + 4;
        else if (!strncmp(argv[i], "adf=", 4)) adf = argv[i] + 4;
        else { fprintf(stderr, "unknown argument: %s\n", argv[i]); return 2; }
    }
    if (!kick) { fprintf(stderr, "kick=FILE is required\n"); return 2; }

    unsigned char *kb = 0, *eb = 0, *ab = 0;
    long kn = slurp(kick, &kb);
    long en = ext ? slurp(ext, &eb) : 0;
    long an = adf ? slurp(adf, &ab) : 0;

    unsigned ko = HDR, eo = ko + kn, ao = eo + en;

    unsigned char hdr[HDR] = {0};
    memcpy(hdr, "1200PACK", 8);
    put32(hdr + 8, 1);
    put32(hdr + 12, ko);        put32(hdr + 16, (unsigned)kn);
    put32(hdr + 20, en ? eo : 0); put32(hdr + 24, (unsigned)en);
    put32(hdr + 28, an ? ao : 0); put32(hdr + 32, (unsigned)an);

    FILE *o = fopen(argv[1], "wb");
    if (!o) { perror(argv[1]); return 1; }
    fwrite(hdr, 1, HDR, o);
    fwrite(kb, 1, kn, o);
    if (en) fwrite(eb, 1, en, o);
    if (an) fwrite(ab, 1, an, o);
    fclose(o);

    printf("%s: kick %ld KB%s%s -> %ld bytes\n", argv[1], kn / 1024,
           en ? ", ext" : "", an ? ", adf" : "", (long)HDR + kn + en + an);
    free(kb); free(eb); free(ab);
    return 0;
}
