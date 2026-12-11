#pragma once
#include <stdbool.h>
#include <stddef.h>

/* Song title from a Shoutcast/Icecast metadata block ("StreamTitle='...';").
 * False when the block has no title, so the current one should stay. */
bool icy_title(const char *meta, char *out, size_t n);

/* Shoutcast/Icecast interleave metadata with the audio: after every `metaint` audio
 * bytes comes a length byte (x16 bytes) and that much metadata. icy_split takes the
 * stream in any pieces, hands the audio to audio() and each whole block to meta();
 * it returns false as soon as audio() does. */
typedef struct {
    int metaint;                 /* 0: the stream carries no metadata */
    int state;                   /* 0 audio, 1 length byte, 2 metadata */
    size_t audio_left, meta_left, meta_pos;
    char meta[4096 + 1];         /* a block is at most 255 x 16 bytes */
} IcySplit;

void icy_start(IcySplit *c, int metaint);
bool icy_split(IcySplit *c, const unsigned char *d, size_t n,
               bool (*audio)(void *u, const unsigned char *p, size_t n),
               void (*meta)(void *u, const char *block), void *u);

/* First stream URL in a .pls or .m3u playlist: 1 found, 2 an HLS playlist, 0 none */
int parse_playlist(const char *pl, char *out, size_t outn);

/* Appends code point cp to out as UTF-8, if it fits with the closing NUL */
void put_utf8(char *out, size_t *o, size_t n, unsigned cp);
