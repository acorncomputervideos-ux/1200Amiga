/*
 * platform.c - Linux host build: runs the same boot sequence as the bare
 * metal image, reading the Kickstart from a file named on the command line.
 */
#define _POSIX_C_SOURCE 200809L
#include "../platform.h"
#include "../../core/amiga.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void kernel_main(void);

static uint8_t *rom_data, *ext_data;
static size_t rom_len, ext_len;
static const char *screenshot, *adf_path;
static uint8_t *adf_data;
static int save_adf, run_seconds, disk_speed = 1;
static void usage(void) __attribute__((noreturn));

/* -a: the sound, as a 48 kHz 16-bit stereo WAV file. */
static FILE *wav;
static uint32_t wav_frames;

static void put_le(FILE *f, uint32_t v, int bytes)
{
    for (int i = 0; i < bytes; i++) fputc((int)(v >> (8 * i)) & 0xFF, f);
}

static void wav_header(FILE *f, uint32_t frames)
{
    uint32_t data = frames * 4;
    fputs("RIFF", f); put_le(f, 36 + data, 4); fputs("WAVEfmt ", f);
    put_le(f, 16, 4); put_le(f, 1, 2); put_le(f, 2, 2);          /* PCM, stereo */
    put_le(f, 48000, 4); put_le(f, 48000 * 4, 4); put_le(f, 4, 2); put_le(f, 16, 2);
    fputs("data", f); put_le(f, data, 4);
}

void plat_audio(const int16_t *samples, uint32_t n)
{
    if (!wav) return;
    for (uint32_t i = 0; i < n * 2; i++) put_le(wav, (uint16_t)samples[i], 2);
    wav_frames += n;
}

static void wav_close(void)
{
    if (!wav) return;
    rewind(wav);
    wav_header(wav, wav_frames);
    fclose(wav);
    wav = NULL;
}
static double every;                     /* -e: seconds between screenshots */

/* -c: scripted button presses, each held for 10 frames (0.2 s). */
#define MAX_CLICKS 32
#define CLICK_FRAMES 10
static struct { uint32_t frame; unsigned buttons; } clicks[MAX_CLICKS];
static int nclicks;

/* -m: scripted mouse moves, at most MOVE_STEP counts per frame on each axis. */
#define MAX_MOVES 32
#define MOVE_STEP 8
static struct { uint32_t frame; int dx, dy; } moves[MAX_MOVES];
static int nmoves;

/* -k / -K: scripted key events (raw code, | 0x80 on release), sent from
 * their time on at KEYS_PER_FRAME a frame: about 25 characters a second. */
#define MAX_KEY_EVENTS 4096
#define KEYS_PER_FRAME 2
static struct { uint32_t frame; uint8_t code; } key_events[MAX_KEY_EVENTS];
static int nkey_events, next_key_event;

static void key_event(uint32_t frame, uint8_t code)
{
    if (nkey_events < MAX_KEY_EVENTS) {
        key_events[nkey_events].frame = frame;
        key_events[nkey_events++].code = code;
    }
}

/* US layout: the raw code for each printable character, and whether it
 * needs Shift. */
static int ascii_key(char ch, bool *shift)
{
    static const char plain[] = "`1234567890-=\\";             /* 0x00-0x0D */
    static const char shifted[] = "~!@#$%^&*()_+|";
    static const char row1[] = "qwertyuiop[]", row1s[] = "QWERTYUIOP{}";   /* 0x10 */
    static const char row2[] = "asdfghjkl;'", row2s[] = "ASDFGHJKL:\"";    /* 0x20 */
    static const char row3[] = "zxcvbnm,./", row3s[] = "ZXCVBNM<>?";       /* 0x31 */
    const char *p;
    *shift = false;
    if (ch == ' ') return 0x40;
    if (ch == '\n') return KEY_RETURN;
    if (ch == '\t') return KEY_TAB;
    if (ch == '\b') return KEY_BACKSPACE;
    if (ch == 0x1B) return KEY_ESC;
    if (ch && (p = strchr(plain, ch)))  return (int)(p - plain);
    if (ch && (p = strchr(row1, ch)))   return 0x10 + (int)(p - row1);
    if (ch && (p = strchr(row2, ch)))   return 0x20 + (int)(p - row2);
    if (ch && (p = strchr(row3, ch)))   return 0x31 + (int)(p - row3);
    *shift = true;
    if (ch && (p = strchr(shifted, ch))) return (int)(p - shifted);
    if (ch && (p = strchr(row1s, ch)))  return 0x10 + (int)(p - row1s);
    if (ch && (p = strchr(row2s, ch)))  return 0x20 + (int)(p - row2s);
    if (ch && (p = strchr(row3s, ch)))  return 0x31 + (int)(p - row3s);
    return -1;
}

/* -k SECS:TEXT types TEXT; \n \t \b \e are Return, Tab, Backspace, Esc. */
static void add_text(const char *val)
{
    char *end;
    double t = strtod(val, &end);
    if (*end != ':' || t < 0) usage();
    uint32_t frame = (uint32_t)(t * 50 + 0.5) + 1;
    for (const char *p = end + 1; *p; p++) {
        char ch = *p;
        if (ch == '\\' && p[1]) {
            p++;
            ch = *p == 'n' ? '\n' : *p == 't' ? '\t' : *p == 'b' ? '\b' : *p == 'e' ? 0x1B : *p;
        }
        bool shift;
        int code = ascii_key(ch, &shift);
        if (code < 0) { fprintf(stderr, "-k: no key for '%c'\n", ch); continue; }
        if (shift) key_event(frame, KEY_LSHIFT);
        key_event(frame, (uint8_t)code);
        key_event(frame, (uint8_t)(code | KEY_RELEASE));
        if (shift) key_event(frame, KEY_LSHIFT | KEY_RELEASE);
    }
}

/* -K SECS:CODE[,CODE...] sends raw codes in hex (add 80 for a release). */
static void add_raw_keys(const char *val)
{
    char *end;
    double t = strtod(val, &end);
    if (*end != ':' || t < 0) usage();
    uint32_t frame = (uint32_t)(t * 50 + 0.5) + 1;
    for (const char *p = end + 1; *p; ) {
        unsigned long code = strtoul(p, &end, 16);
        if (end == p || code > 0xFF) usage();
        key_event(frame, (uint8_t)code);
        p = *end == ',' ? end + 1 : end;
    }
}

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

static void save_ppm(const char *path, const uint32_t *fb, int w, int h)
{
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    fprintf(f, "P6 %d %d 255\n", w, h * 2);
    for (int y = 0; y < h * 2; y++)
        for (int x = 0; x < w; x++) {
            uint32_t p = fb[(y / 2) * w + x];
            fputc((int)(p >> 16) & 0xFF, f); fputc((int)(p >> 8) & 0xFF, f); fputc((int)p & 0xFF, f);
        }
    fclose(f);
}

/* With -s FILE the last frame is saved as a PPM image (lines doubled); with
 * -e SECS too, also one every SECS seconds as FILE-<seconds>s.ppm. */
void plat_present(const uint32_t *fb, int w, int h, uint32_t frame)
{
    if (!screenshot) return;
    if (frame == PLAT_LAST_FRAME) { save_ppm(screenshot, fb, w, h); return; }
    uint32_t step = (uint32_t)(every * 50 + 0.5);
    if (!step || frame % step) return;
    char path[1024];
    size_t n = strlen(screenshot);
    int base = n > 4 && !strcmp(screenshot + n - 4, ".ppm") ? (int)n - 4 : (int)n;
    snprintf(path, sizeof path, "%.*s-%05.1fs.ppm", base, screenshot, frame / 50.0);
    save_ppm(path, fb, w, h);
}

static int step(int *left)
{
    int s = *left > MOVE_STEP ? MOVE_STEP : *left < -MOVE_STEP ? -MOVE_STEP : *left;
    *left -= s;
    return s;
}

void plat_poll_input(uint32_t frame, plat_input_t *in)
{
    *in = (plat_input_t){0};
    for (int i = 0; i < nclicks; i++)
        if (frame >= clicks[i].frame && frame < clicks[i].frame + CLICK_FRAMES)
            in->buttons |= clicks[i].buttons;
    for (int i = 0; i < nmoves; i++)
        if (frame >= moves[i].frame) {
            in->mouse_dx += step(&moves[i].dx);
            in->mouse_dy += step(&moves[i].dy);
        }
    while (next_key_event < nkey_events && in->nkeys < KEYS_PER_FRAME &&
           key_events[next_key_event].frame <= frame)
        in->keys[in->nkeys++] = key_events[next_key_event++].code;
}

static void add_move(const char *val)
{
    double t; int dx, dy;
    if (sscanf(val, "%lf:%d,%d", &t, &dx, &dy) != 3 || t < 0) usage();
    if (nmoves < MAX_MOVES) {
        moves[nmoves].frame = (uint32_t)(t * 50 + 0.5) + 1;
        moves[nmoves].dx = dx;
        moves[nmoves++].dy = dy;
    }
}

static void add_click(const char *val)
{
    char *end;
    double t = strtod(val, &end);
    unsigned b = *end == 'r' ? AMIGA_BTN_RMB : *end == 'j' ? AMIGA_BTN_FIRE2 : AMIGA_BTN_LMB;
    if (nclicks < MAX_CLICKS && t >= 0) {
        clicks[nclicks].frame = (uint32_t)(t * 50 + 0.5) + 1;
        clicks[nclicks++].buttons = b;
    }
}

uint8_t *plat_adf(int *write_protected)
{
    *write_protected = 0;
    return adf_data;
}

void plat_adf_changed(const uint8_t *adf)
{
    if (!save_adf) {
        fprintf(stderr, "DF0 was written to; run with -w to save the changes to %s\n", adf_path);
        return;
    }
    FILE *f = fopen(adf_path, "wb");
    if (!f || fwrite(adf, 1, 901120, f) != 901120) perror(adf_path);
    else fprintf(stderr, "Saved DF0 changes to %s\n", adf_path);
    if (f) fclose(f);
}

int plat_run_seconds(int suggested) { return run_seconds ? run_seconds : suggested; }
int plat_disk_speed(void) { return disk_speed; }

static uint8_t *load(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    uint8_t *d = malloc(1024 * 1024);
    *len = fread(d, 1, 1024 * 1024, f);
    fclose(f);
    return d;
}

void plat_halt(void) { wav_close(); fflush(stdout); exit(0); }

static void usage(void)
{
    fprintf(stderr,
        "usage: amiga1200 [options] [kickstart.rom [extended.rom]]\n"
        "  -s FILE   save the last frame as a PPM image\n"
        "  -d FILE   insert an ADF disk image in DF0\n"
        "  -w        save changes the Amiga makes to the ADF\n"
        "  -t SECS   run the ROM for SECS seconds of A1200 time\n"
        "  -f N      spin the floppy N times faster than real\n"
        "  -c SECS   click the left mouse button at SECS seconds (repeatable;\n"
        "            SECSr for the right button, SECSj for joystick fire)\n"
        "  -m SECS:DX,DY  move the mouse DX,DY counts from SECS seconds on,\n"
        "            8 counts a frame (repeatable)\n"
        "  -e SECS   with -s, also save a frame every SECS seconds\n"
        "  -a FILE   record the sound as a 48 kHz stereo WAV file\n"
        "  -k SECS:TEXT  type TEXT from SECS seconds on (\\n Return, \\t Tab,\n"
        "            \\b Backspace, \\e Esc; repeatable)\n"
        "  -K SECS:CODE,...  send raw key codes in hex (+80 = release)\n");
    exit(2);
}

int main(int argc, char **argv)
{
    int i = 1;
    for (; i < argc && argv[i][0] == '-'; i++) {
        const char *opt = argv[i];
        if (!strcmp(opt, "-w")) { save_adf = 1; continue; }
        if (i + 1 >= argc) usage();
        const char *val = argv[++i];
        if (!strcmp(opt, "-s")) screenshot = val;
        else if (!strcmp(opt, "-d")) adf_path = val;
        else if (!strcmp(opt, "-t")) run_seconds = atoi(val);
        else if (!strcmp(opt, "-f")) disk_speed = atoi(val) > 0 ? atoi(val) : 1;
        else if (!strcmp(opt, "-c")) add_click(val);
        else if (!strcmp(opt, "-m")) add_move(val);
        else if (!strcmp(opt, "-k")) add_text(val);
        else if (!strcmp(opt, "-K")) add_raw_keys(val);
        else if (!strcmp(opt, "-a")) {
            if (!(wav = fopen(val, "wb"))) { perror(val); return 1; }
            wav_header(wav, 0);
        }
        else if (!strcmp(opt, "-e")) every = atof(val);
        else usage();
    }
    if (adf_path) {
        size_t len;
        adf_data = load(adf_path, &len);
        if (len != 901120) {
            fprintf(stderr, "%s: %zu bytes; only 880 KB double-density ADFs are supported\n", adf_path, len);
            return 1;
        }
    }
    if (i < argc) rom_data = load(argv[i++], &rom_len);
    if (i < argc) ext_data = load(argv[i++], &ext_len);
    kernel_main();
    return 0;
}
