#include "mfm.h"

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

/* Store a long's data bits (clock bits added later) as two words. */
static void put_long(uint16_t *w, uint32_t v)
{
    w[0] = (uint16_t)(v >> 16);
    w[1] = (uint16_t)v;
}

/* Odd/even split of n longs: n odd longs then n even longs, data bits only. */
static void split(uint16_t *w, const uint8_t *src, int n)
{
    for (int i = 0; i < n; i++) {
        uint32_t v = be32(src + i * 4);
        put_long(w + i * 2, (v >> 1) & 0x55555555u);
        put_long(w + (n + i) * 2, v & 0x55555555u);
    }
}

/* XOR of n data-bit longs. */
static uint32_t checksum(const uint16_t *w, int longs)
{
    uint32_t c = 0;
    for (int i = 0; i < longs; i++) c ^= ((uint32_t)w[i * 2] << 16 | w[i * 2 + 1]);
    return c & 0x55555555u;
}

/* Add MFM clock bits: a clock bit is 1 between two zero data bits. */
static void add_clocks(uint16_t *w, int n, uint16_t prev)
{
    for (int i = 0; i < n; i++) {
        uint32_t v = w[i];
        uint32_t lv = (uint32_t)prev << 16 | v;
        uint32_t zeros = 0x55555555u & ~lv;
        uint32_t clocks = (zeros << 1) & (zeros >> 1);
        w[i] = (uint16_t)(v | clocks);
        prev = w[i];
    }
}

void mfm_encode_track(uint16_t *mfm, const uint8_t *data, int track)
{
    for (int s = 0; s < ADF_SECTORS; s++) {
        uint16_t *w = mfm + s * MFM_SECTOR_WORDS;
        w[0] = w[1] = 0xAAAA;
        w[2] = w[3] = MFM_SYNC;

        uint8_t info[4] = { 0xFF, (uint8_t)track, (uint8_t)s, (uint8_t)(ADF_SECTORS - s) };
        uint8_t label[16] = {0};
        uint16_t *body = w + 4;              /* info, label, checksums, data */
        split(body, info, 1);                /* words 0-3   */
        split(body + 4, label, 4);           /* words 4-19  */
        split(body + 28, data + s * ADF_SECTOR_SIZE, 128);   /* words 28-539 */

        uint32_t hck = checksum(body, 10);   /* info + label */
        put_long(body + 20, (hck >> 1) & 0x55555555u);
        put_long(body + 22, hck & 0x55555555u);
        uint32_t dck = checksum(body + 28, 256);
        put_long(body + 24, (dck >> 1) & 0x55555555u);
        put_long(body + 26, dck & 0x55555555u);

        add_clocks(body, MFM_SECTOR_WORDS - 4, MFM_SYNC);
    }
    for (int i = ADF_SECTORS * MFM_SECTOR_WORDS; i < MFM_TRACK_WORDS; i++) mfm[i] = 0xAAAA;
    /* A zero-byte word after a word ending in a 1 bit has no leading clock. */
    for (int s = 1; s <= ADF_SECTORS; s++) {
        int i = s * MFM_SECTOR_WORDS;
        if (mfm[i - 1] & 1) mfm[i] = 0x2AAA;
    }
}

/* Join an odd and an even long back into one. */
static uint32_t join(const uint16_t *odd, const uint16_t *even)
{
    uint32_t o = (uint32_t)odd[0] << 16 | odd[1], e = (uint32_t)even[0] << 16 | even[1];
    return (o & 0x55555555u) << 1 | (e & 0x55555555u);
}

unsigned mfm_decode_track(const uint16_t *mfm, int n, uint8_t *data, int track)
{
    static uint16_t sec[MFM_SECTOR_WORDS];
    unsigned found = 0;
    for (int i = 0; i < n; i++) {
        if (mfm[i] != MFM_SYNC) continue;
        int start = i + 1;
        while (mfm[start % n] == MFM_SYNC && start < i + 4) start++;
        for (int k = 0; k < MFM_SECTOR_WORDS - 4; k++) sec[k] = mfm[(start + k) % n];
        i = start;

        uint32_t info = join(sec, sec + 2);
        int t = (info >> 16) & 0xFF, s = (info >> 8) & 0xFF;
        if ((info >> 24) != 0xFF || t != track || s >= ADF_SECTORS) continue;
        if (join(sec + 20, sec + 22) != checksum(sec, 10)) continue;
        if (join(sec + 24, sec + 26) != checksum(sec + 28, 256)) continue;
        for (int l = 0; l < 128; l++)
            put_be32(data + s * ADF_SECTOR_SIZE + l * 4, join(sec + 28 + l * 2, sec + 28 + 256 + l * 2));
        found |= 1u << s;
    }
    return found;
}
