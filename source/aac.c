/*
 * Meer Radio - AAC (ADTS) stream decoder
 *
 * Internet radio AAC comes as a stream of ADTS frames. Helix wants one whole
 * frame per call, so bytes are collected here until a full frame is in, then
 * decoded into a PCM staging buffer that aac_read() hands out in any size.
 * Helix decodes AAC-LC and HE-AAC v1 (SBR); HE-AAC v2 streams play their
 * mono core, since Helix has no parametric stereo.
 */
#include <stdlib.h>
#include <string.h>
#include "aac.h"
#include "aacdec.h"

/* allocator hooks the Helix sources call (see helix-aac/utils/helix_memory.h) */
void *helix_malloc(int size) { return malloc((size_t)size); }
void helix_free(void *ptr) { free(ptr); }

#define IN_SIZE (16 * 1024)              /* room for two max-size ADTS frames (8191 bytes) */
#define PCM_MAX (AAC_MAX_NCHANS * 2048)  /* one HE-AAC frame, interleaved */

struct AacStream {
    HAACDecoder h;
    unsigned char in[IN_SIZE];
    size_t in_pos, in_len;
    short pcm[PCM_MAX];
    size_t pcm_pos, pcm_len;             /* in bytes */
    int rate, chans;
    int sbr;
    int synced;
};

AacStream *aac_new(void) { return calloc(1, sizeof(AacStream)); }

void aac_free(AacStream *a) {
    if (!a) return;
    if (a->h) AACFreeDecoder(a->h);
    free(a);
}

void aac_reset(AacStream *a) {
    /* Helix keeps per-stream state (file format, SBR), so each stream gets a fresh decoder */
    if (a->h) AACFreeDecoder(a->h);
    a->h = AACInitDecoder();
    a->in_pos = a->in_len = a->pcm_pos = a->pcm_len = 0;
    a->rate = a->chans = a->sbr = 0;
    a->synced = 0;
}

static void compact(AacStream *a) {
    if (a->in_pos == 0) return;
    memmove(a->in, a->in + a->in_pos, a->in_len - a->in_pos);
    a->in_len -= a->in_pos;
    a->in_pos = 0;
}

void aac_feed(AacStream *a, const unsigned char *d, size_t n) {
    if (n > IN_SIZE) { d += n - IN_SIZE; n = IN_SIZE; }
    compact(a);
    if (a->in_len + n > IN_SIZE) {       /* only after a run of undecodable data: drop the oldest */
        size_t drop = a->in_len + n - IN_SIZE;
        memmove(a->in, a->in + drop, a->in_len - drop);
        a->in_len -= drop;
        a->synced = 0;
    }
    memcpy(a->in + a->in_len, d, n);
    a->in_len += n;
}

/* 12-bit ADTS sync with layer 00 (an MP3 header never has layer 00) */
static int is_sync(const unsigned char *p) { return p[0] == 0xFF && (p[1] & 0xF6) == 0xF0; }

static size_t frame_len(const unsigned char *p) {
    return ((size_t)(p[3] & 3) << 11) | ((size_t)p[4] << 3) | (p[5] >> 5);
}

static int decode_frame(AacStream *a) {
    if (!a->h) return AAC_ERR;
    for (;;) {
        unsigned char *p = a->in + a->in_pos;
        size_t left = a->in_len - a->in_pos;
        if (left < 7) { compact(a); return AAC_NEED_MORE; }
        if (!is_sync(p)) { a->synced = 0; a->in_pos++; continue; }
        size_t fl = frame_len(p);
        if (fl < 7) { a->in_pos++; continue; }
        /* until locked on, believe a sync only if the next frame starts where this one ends */
        size_t need = a->synced ? fl : fl + 2;
        if (left < need) { compact(a); return AAC_NEED_MORE; }
        if (!a->synced && !is_sync(p + fl)) { a->in_pos++; continue; }
        a->in_pos += fl;
        /* shortcut: frames holding several raw data blocks are skipped; radio streams send
         * one block per frame. Decode them block by block if such a stream turns up. */
        if (p[6] & 3) continue;

        unsigned char *ip = p;
        int bytes = (int)fl;
        if (AACDecode(a->h, &ip, &bytes, a->pcm)) { a->synced = 0; return AAC_ERR; }
        a->synced = 1;

        AACFrameInfo fi;
        AACGetLastFrameInfo(a->h, &fi);
        a->pcm_pos = 0;
        a->pcm_len = (size_t)fi.outputSamps * sizeof(short);
        if (fi.sampRateOut != a->rate || fi.nChans != a->chans) {
            a->rate = fi.sampRateOut;
            a->chans = fi.nChans;
            a->sbr = fi.sampRateOut > fi.sampRateCore;
            return AAC_NEW_FORMAT;
        }
        return AAC_OK;
    }
}

int aac_read(AacStream *a, unsigned char *out, size_t n, size_t *done) {
    *done = 0;
    while (*done < n) {
        if (a->pcm_pos == a->pcm_len) {
            int r = decode_frame(a);
            if (r != AAC_OK) return r;
        }
        size_t k = a->pcm_len - a->pcm_pos;
        if (k > n - *done) k = n - *done;
        memcpy(out + *done, (unsigned char *)a->pcm + a->pcm_pos, k);
        a->pcm_pos += k;
        *done += k;
    }
    return AAC_OK;
}

void aac_format(const AacStream *a, int *rate, int *chans) {
    *rate = a->rate;
    *chans = a->chans;
}

int aac_sbr(const AacStream *a) { return a->sbr; }
