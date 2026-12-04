#pragma once
/*
 * AAC (ADTS) stream decoder on top of the Helix fixed-point HE-AAC decoder.
 * Works like mpg123's feed API: push raw stream bytes with aac_feed(), pull
 * interleaved signed 16-bit PCM with aac_read().
 */
#include <stddef.h>

enum {
    AAC_OK = 0,
    AAC_NEED_MORE,    /* feed more bytes */
    AAC_NEW_FORMAT,   /* rate/channels changed: check aac_format() before reading on */
    AAC_ERR           /* a frame failed to decode and was dropped */
};

typedef struct AacStream AacStream;

AacStream *aac_new(void);
void aac_free(AacStream *a);
void aac_reset(AacStream *a);                     /* call when a new stream starts */
void aac_feed(AacStream *a, const unsigned char *d, size_t n);
int  aac_read(AacStream *a, unsigned char *out, size_t n, size_t *done);
void aac_format(const AacStream *a, int *rate, int *chans);
int  aac_sbr(const AacStream *a);                 /* 1: HE-AAC, the highs are rebuilt by SBR */
