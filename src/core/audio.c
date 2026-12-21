/*
 * audio.c - Paula audio: four channels, DMA and manual mode, mixed to
 * 48 kHz stereo.
 *
 * Interrupts follow the Hardware Reference Manual's audio state machine:
 * AUDx is requested when a channel latches AUDxLC/AUDxLEN (when its DMA
 * starts, and again each time a block ends and it reloads), so a player
 * can queue the next block from the interrupt. In manual mode (DMA off,
 * CPU writes AUDxDAT) it is requested as each word starts playing.
 *
 * Not yet: ADKCON volume/period modulation, and DMA timing within a line
 * (the CPU's writes for a line land before that line's audio is mixed).
 */
#include "audio.h"

#include "amiga.h"
#include "custom.h"

#include <string.h>

enum { CH_IDLE, CH_DMA, CH_MANUAL };

#define FRAC        16                              /* time unit: 1/65536 colour clock */
#define CCK_HZ      3546895ull                      /* PAL colour clock               */
#define OUT_LEN     ((CCK_HZ << FRAC) / AUDIO_RATE) /* one output sample              */
#define LINE_LEN    ((uint64_t)PAL_CCKS_PER_LINE << FRAC)
#define NEVER       UINT64_MAX
#define MIN_DMA_PER 124u                            /* DMA can't fetch any faster     */

static uint16_t rd(amiga_t *a, uint32_t p)
{
    p &= CHIP_RAM_SIZE - 2;
    return (uint16_t)(a->chip_ram[p] << 8 | a->chip_ram[p + 1]);
}

static void irq(amiga_t *a, int i) { custom_raise(a, (uint16_t)(INT_AUD0 << i)); }

static uint32_t period(const audio_channel_t *ch)
{
    uint32_t p = ch->per ? ch->per : 65536u;
    return ch->state == CH_DMA && p < MIN_DMA_PER ? MIN_DMA_PER : p;
}

static int32_t level(const audio_channel_t *ch, uint8_t sample)
{
    return (int32_t)(int8_t)sample * (ch->vol > 64 ? 64 : ch->vol);
}

/* Latch the block's start and length, as the hardware does at DMA start
 * and at the end of every block. */
static void latch(amiga_t *a, int i)
{
    audio_channel_t *ch = &a->audio.ch[i];
    ch->pt = ch->lc;
    ch->cnt = ch->len ? ch->len : 65536u;
    irq(a, i);
}

static void fetch(amiga_t *a, int i)
{
    audio_channel_t *ch = &a->audio.ch[i];
    ch->dat = rd(a, ch->pt);
    ch->pt += 2;
    if (--ch->cnt == 0) latch(a, i);
}

/* Start playing the word in dat: its high byte first. */
static void play_word(audio_channel_t *ch)
{
    ch->byte = 0;
    ch->out = level(ch, (uint8_t)(ch->dat >> 8));
    ch->cck_left = period(ch);
}

/* The current sample's period is over: move to the next one. */
static void next_sample(amiga_t *a, int i)
{
    audio_channel_t *ch = &a->audio.ch[i];
    if (ch->byte == 0) {
        ch->byte = 1;
        ch->out = level(ch, (uint8_t)ch->dat);
        ch->cck_left = period(ch);
        return;
    }
    if (ch->state == CH_DMA) {
        fetch(a, i);
        play_word(ch);
    } else if (ch->dat_pending) {               /* manual mode, next word */
        ch->dat_pending = false;
        irq(a, i);
        play_word(ch);
    } else {
        ch->state = CH_IDLE;                    /* the output holds its level */
    }
}

void audio_reset(amiga_t *a)
{
    memset(&a->audio, 0, sizeof a->audio);
}

void audio_dmacon(amiga_t *a, uint16_t old)
{
    uint16_t now = a->custom.dmacon;
    for (int i = 0; i < 4; i++) {
        bool was = (old & DMA_EN) && (old & (1u << i));
        bool on  = (now & DMA_EN) && (now & (1u << i));
        audio_channel_t *ch = &a->audio.ch[i];
        if (on && !was) {
            ch->state = CH_DMA;
            latch(a, i);
            fetch(a, i);
            play_word(ch);
        } else if (!on && was) {
            ch->state = CH_IDLE;
            ch->out = 0;
        }
    }
}

void audio_write(amiga_t *a, uint32_t reg, uint16_t v)
{
    int i = (int)((reg - 0x0A0) >> 4);
    audio_channel_t *ch = &a->audio.ch[i];
    switch (reg & 0xF) {
    case 0x0: ch->lc = (ch->lc & 0xFFFF) | (uint32_t)(v & 0x1F) << 16; break;
    case 0x2: ch->lc = (ch->lc & 0x1F0000) | (v & 0xFFFE); break;
    case 0x4: ch->len = v; break;
    case 0x6: ch->per = v; break;
    case 0x8: ch->vol = (uint8_t)(v & 0x7F); break;
    case 0xA:                                   /* AUDxDAT */
        ch->dat_pending = false;
        if (ch->state == CH_DMA) { ch->dat = v; break; }
        if (ch->state == CH_MANUAL) { ch->dat = v; ch->dat_pending = true; break; }
        ch->state = CH_MANUAL;                  /* idle: start playing now */
        ch->dat = v;
        irq(a, i);
        play_word(ch);
        break;
    }
}

/* The "LED" filter: a 2-pole Butterworth low-pass at 3.3 kHz, switched on
 * when CIA-A PA1 is low (the power LED bright). */
static float led_filter(audio_t *au, int side, float x)
{
    static const float b0 = 0.034967635f, b1 = 0.069935269f, b2 = 0.034967635f;
    static const float a1 = -1.405803217f, a2 = 0.545673755f;
    float *xs = au->f_x[side], *ys = au->f_y[side];
    float y = b0 * x + b1 * xs[0] + b2 * xs[1] - a1 * ys[0] - a2 * ys[1];
    xs[1] = xs[0]; xs[0] = x;
    ys[1] = ys[0]; ys[0] = y;
    return y;
}

static int16_t clamp16(float v)
{
    return v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int16_t)v;
}

static void emit(amiga_t *a)
{
    audio_t *au = &a->audio;
    /* Two channels of +-8192 per side: scale x2 to fill 16 bits. */
    float l = (float)(au->acc_l * 2 / (int64_t)OUT_LEN);
    float r = (float)(au->acc_r * 2 / (int64_t)OUT_LEN);
    au->acc_l = au->acc_r = 0;
    au->phase = 0;
    if (!(cia_port_a(&a->cia_a) & 0x02)) {
        l = led_filter(au, 0, l);
        r = led_filter(au, 1, r);
    }
    if (au->frames >= AUDIO_BUF_FRAMES) { au->dropped++; return; }
    au->buf[au->frames * 2]     = clamp16(l);
    au->buf[au->frames * 2 + 1] = clamp16(r);
    au->frames++;
}

void audio_run_line(amiga_t *a)
{
    audio_t *au = &a->audio;
    uint64_t left[4];                           /* time to each channel's next sample */
    for (int i = 0; i < 4; i++)
        left[i] = au->ch[i].state == CH_IDLE ? NEVER : (uint64_t)au->ch[i].cck_left << FRAC;

    for (uint64_t t = 0; t < LINE_LEN; ) {
        uint64_t dt = LINE_LEN - t;
        if (OUT_LEN - au->phase < dt) dt = OUT_LEN - au->phase;
        for (int i = 0; i < 4; i++) if (left[i] < dt) dt = left[i];

        int64_t l = au->ch[0].out + au->ch[3].out, r = au->ch[1].out + au->ch[2].out;
        au->acc_l += l * (int64_t)dt;
        au->acc_r += r * (int64_t)dt;
        au->phase += dt;
        t += dt;
        if (au->phase >= OUT_LEN) emit(a);

        for (int i = 0; i < 4; i++) {
            if (left[i] == NEVER) continue;
            left[i] -= dt;
            if (left[i]) continue;
            next_sample(a, i);
            left[i] = au->ch[i].state == CH_IDLE ? NEVER : (uint64_t)au->ch[i].cck_left << FRAC;
        }
    }
    /* Keep whole colour clocks left for the next line (they always are:
     * channel events fall on colour clock boundaries). */
    for (int i = 0; i < 4; i++)
        if (left[i] != NEVER) au->ch[i].cck_left = (uint32_t)(left[i] >> FRAC);
}

uint32_t audio_take(amiga_t *a, int16_t *dst, uint32_t max)
{
    audio_t *au = &a->audio;
    uint32_t n = au->frames < max ? au->frames : max;
    memcpy(dst, au->buf, n * 4u);
    memmove(au->buf, au->buf + n * 2, (au->frames - n) * 4u);
    au->frames -= n;
    return n;
}
