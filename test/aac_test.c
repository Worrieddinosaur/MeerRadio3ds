/*
 * Host-side check for source/aac.c (runs on a PC, not the 3DS).
 *
 *   curl -s --max-time 15 -o sample.aac <some ADTS .aac stream URL>
 *   gcc -O2 -DUSE_DEFAULT_STDLIB -Isource -Isource/helix-aac \
 *       test/aac_test.c source/aac.c source/helix-aac/[a-z]*.c -lm -o aac_test
 *   ./aac_test sample.aac [out.wav]
 *
 * Pass 1 feeds the file in odd-sized chunks, the way the network delivers it.
 * Pass 2 starts mid-frame and has junk spliced in, to check that it re-syncs.
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aac.h"

typedef struct { long samples; int rate, chans, errs, formats; double rms; } Result;

static Result run(const unsigned char *d, size_t n, FILE *wav) {
    Result r = {0};
    AacStream *a = aac_new();
    assert(a);
    aac_reset(a);
    static unsigned char out[2048 * 2 * 2];   /* FRAMES * stereo * s16, like player.c */
    size_t pos = 0, chunk = 1;
    double sum = 0;
    for (;;) {
        size_t done = 0;
        int rc = aac_read(a, out, sizeof out, &done);
        for (size_t i = 0; i + 1 < done; i += 2) {
            double x = (short)(out[i] | out[i + 1] << 8) / 32768.0;
            sum += x * x;
        }
        r.samples += (long)(done / 2);
        if (wav && done) fwrite(out, 1, done, wav);
        if (rc == AAC_NEW_FORMAT) { aac_format(a, &r.rate, &r.chans); r.formats++; continue; }
        if (rc == AAC_ERR) { r.errs++; continue; }   /* like player.c: no feed after an error */
        if (rc == AAC_NEED_MORE) {
            if (pos >= n) break;
            chunk = chunk * 7 % 4093 + 1;          /* 1..4093 bytes, varying */
            size_t k = n - pos < chunk ? n - pos : chunk;
            aac_feed(a, d + pos, k);
            pos += k;
        }
    }
    aac_free(a);
    r.rms = r.samples ? sqrt(sum / (double)r.samples) : 0;
    return r;
}

static void wav_header(FILE *f, int rate, int chans, long bytes) {
    int br = rate * chans * 2;
    unsigned char h[44] = "RIFF....WAVEfmt \x10\0\0\0\x01\0";
    #define LE32(o, v) do { h[o] = (v) & 255; h[o+1] = ((v) >> 8) & 255; h[o+2] = ((v) >> 16) & 255; h[o+3] = ((v) >> 24) & 255; } while (0)
    LE32(4, 36 + bytes);
    h[22] = (unsigned char)chans; h[23] = 0;
    LE32(24, rate);
    LE32(28, br);
    h[32] = (unsigned char)(chans * 2); h[33] = 0;
    h[34] = 16; h[35] = 0;
    memcpy(h + 36, "data", 4);
    LE32(40, bytes);
    fwrite(h, 1, 44, f);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s file.aac [out.wav]\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb");
    assert(f);
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *d = malloc((size_t)n + 4096);
    assert(d && fread(d, 1, (size_t)n, f) == (size_t)n);
    fclose(f);

    FILE *wav = argc > 2 ? fopen(argv[2], "wb") : NULL;
    if (wav) fseek(wav, 44, SEEK_SET);
    Result a = run(d, (size_t)n, wav);
    if (wav) { fseek(wav, 0, SEEK_SET); wav_header(wav, a.rate, a.chans, a.samples * 2); fclose(wav); }
    printf("clean:   %d Hz, %d ch, %.1f s, %d errors, rms %.4f\n",
           a.rate, a.chans, a.chans ? (double)a.samples / a.chans / a.rate : 0, a.errs, a.rms);
    assert(a.errs == 0 && a.formats == 1);
    assert(a.rate > 0 && (a.chans == 1 || a.chans == 2));
    assert(a.rms > 0.001);                     /* real audio, not silence */

    /* start 333 bytes in (mid-frame) and splice 3000 junk bytes into the middle */
    size_t mid = (size_t)n / 2, junk = 3000;
    unsigned char *e = malloc((size_t)n + junk);
    assert(e);
    memcpy(e, d, mid);
    for (size_t i = 0; i < junk; i++) e[mid + i] = (unsigned char)(i * 37 + (i & 1 ? 0xFF : 0xF1));
    memcpy(e + mid + junk, d + mid, (size_t)n - mid);
    Result b = run(e + 333, (size_t)n + junk - 333, NULL);
    printf("resync:  %d Hz, %d ch, %.1f s, %d errors\n",
           b.rate, b.chans, b.chans ? (double)b.samples / b.chans / b.rate : 0, b.errs);
    assert(b.rate == a.rate && b.chans == a.chans);
    assert(b.errs <= 3);
    assert(b.samples >= a.samples * 95 / 100);  /* lost at most a few frames */

    /* flip a byte every 997 (about one frame in three): corrupt payloads reach Helix
     * and must not crash it; build with -fsanitize=address to check for overruns */
    memcpy(e, d, (size_t)n);
    unsigned s = 1;
    for (size_t i = 500; i < (size_t)n; i += 997) {
        s = s * 1103515245u + 12345u;
        e[i] ^= (unsigned char)((s >> 16) | 1);
    }
    Result c = run(e, (size_t)n, NULL);
    printf("corrupt: %d Hz, %d ch, %.1f s, %d errors\n",
           c.rate, c.chans, c.chans ? (double)c.samples / c.chans / c.rate : 0, c.errs);
    assert(c.samples >= a.samples / 2);

    puts("ok");
    free(d);
    free(e);
    return 0;
}
