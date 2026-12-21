/*
 * audio.h - Paula's four 8-bit audio channels.
 *
 * Channels 0 and 3 are the left speaker, 1 and 2 the right. Each plays
 * signed 8-bit samples from chip RAM by DMA (or written to AUDxDAT by the
 * CPU), one sample every AUDxPER colour clocks, at volume 0-64. The mix is
 * resampled to 48 kHz stereo by averaging over each output sample (a box
 * filter), then the "LED" filter is applied when CIA-A PA1 turns it on.
 */
#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>
#include <stdint.h>

struct amiga;

#define AUDIO_RATE      48000u
#define AUDIO_BUF_FRAMES 4096u        /* stereo frames buffered (~85 ms)  */

typedef struct audio_channel {
    uint32_t lc;              /* AUDxLC: start of the sample              */
    uint16_t len;             /* AUDxLEN: in words (0 = 65536)            */
    uint16_t per;             /* AUDxPER: colour clocks per sample        */
    uint8_t  vol;             /* AUDxVOL: 0-64                            */
    uint16_t dat;             /* AUDxDAT: the word being played           */
    bool     dat_pending;     /* manual mode: CPU wrote the next word     */

    uint32_t pt;              /* DMA pointer                              */
    uint32_t cnt;             /* words left in this block                 */
    uint8_t  state;           /* idle, DMA, manual                        */
    uint8_t  byte;            /* 0: high byte playing, 1: low byte        */
    uint32_t cck_left;        /* colour clocks until the next sample      */
    int32_t  out;             /* current sample x volume (-8192..8128)    */
} audio_channel_t;

typedef struct audio {
    audio_channel_t ch[4];
    uint64_t phase;           /* 1/65536 colour clocks into the current output sample */
    int64_t  acc_l, acc_r;    /* level x time for the current output sample */
    float    f_x[2][2], f_y[2][2];   /* LED filter state, per side      */
    int16_t  buf[AUDIO_BUF_FRAMES * 2];  /* interleaved L, R            */
    uint32_t frames;          /* stereo frames in buf                     */
    uint32_t dropped;         /* frames lost because nobody drained buf   */
} audio_t;

void audio_reset(struct amiga *a);
/* AUDxLCH ... AUDxDAT ($0A0-$0DA). */
void audio_write(struct amiga *a, uint32_t reg, uint16_t v);
/* DMACON changed: start or stop channels. */
void audio_dmacon(struct amiga *a, uint16_t old_dmacon);
/* Advance one raster line (227 colour clocks), mixing into buf. */
void audio_run_line(struct amiga *a);
/* Take up to max stereo frames out of buf; returns how many. */
uint32_t audio_take(struct amiga *a, int16_t *dst, uint32_t max);

#endif
