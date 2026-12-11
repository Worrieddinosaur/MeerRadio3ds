/*
 * Host-side check for source/meta.c (runs on a PC, not the 3DS).
 *
 *   gcc -Isource test/meta_test.c source/meta.c -o meta_test && ./meta_test
 *
 * Also the ICY splitter (audio and metadata blocks woven into one stream, cut anywhere
 * by the network) and the playlist reader.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "meta.h"

/* icy_split callbacks: collect what comes out */
static char audio_out[64], meta_out[256];
static size_t audio_n;
static int metas, stop_after = -1;

static bool on_audio(void *u, const unsigned char *p, size_t n) {
    (void)u;
    if (stop_after >= 0 && audio_n + n > (size_t)stop_after) return false;
    memcpy(audio_out + audio_n, p, n);
    audio_n += n;
    return true;
}

static void on_meta(void *u, const char *block) {
    (void)u;
    snprintf(meta_out, sizeof meta_out, "%s", block);
    metas++;
}

/* feeds the stream in two pieces cut at `cut` (or byte by byte when cut < 0) */
static bool split(const unsigned char *d, size_t n, int metaint, int cut) {
    static IcySplit c;
    icy_start(&c, metaint);
    audio_n = 0; metas = 0; meta_out[0] = 0;
    if (cut < 0) {
        for (size_t i = 0; i < n; i++) if (!icy_split(&c, d + i, 1, on_audio, on_meta, NULL)) return false;
        return true;
    }
    return icy_split(&c, d, (size_t)cut, on_audio, on_meta, NULL) &&
           icy_split(&c, d + cut, n - (size_t)cut, on_audio, on_meta, NULL);
}

static void check_icy(void) {
    /* 8 audio bytes, a 16-byte title block, 8 audio bytes, an empty block, 4 audio bytes */
    static const unsigned char s[] = "AAAAAAAA\001StreamTitle='X';BBBBBBBB\000CCCC";
    size_t n = sizeof s - 1;
    for (int cut = -1; cut <= (int)n; cut++) {
        assert(split(s, n, 8, cut));
        assert(audio_n == 20 && !memcmp(audio_out, "AAAAAAAABBBBBBBBCCCC", 20));
        assert(metas == 1 && !strcmp(meta_out, "StreamTitle='X';"));
    }
    /* no metaint: everything is audio */
    assert(split(s, 12, 0, 5) && audio_n == 12 && metas == 0);
    /* the player gave up (station changed): stop right there */
    stop_after = 10;
    assert(!split(s, n, 8, -1) && audio_n == 10);
    stop_after = -1;
}

static void check_playlist(void) {
    char url[128];
    assert(parse_playlist("[playlist]\nNumberOfEntries=1\nFile1=http://a.b/live\nTitle1=x\n", url, sizeof url) == 1 &&
           !strcmp(url, "http://a.b/live"));
    assert(parse_playlist("#EXTM3U\r\n#EXTINF:-1,Radio\r\n  https://c.d/s.mp3 \t\r\n", url, sizeof url) == 1 &&
           !strcmp(url, "https://c.d/s.mp3"));
    assert(parse_playlist("#EXTM3U\n#EXT-X-VERSION:3\nhttps://e.f/seg1.ts\n", url, sizeof url) == 2);   /* HLS */
    assert(parse_playlist("no stream here\n", url, sizeof url) == 0 && parse_playlist(NULL, url, sizeof url) == 0);
}

static void check(const char *meta, const char *want) {
    char t[256] = "unchanged";
    bool ok = icy_title(meta, t, sizeof t);
    if (!want) { assert(!ok && !strcmp(t, "unchanged")); return; }
    if (!ok || strcmp(t, want)) { printf("got \"%s\", want \"%s\"\n", t, want); assert(0); }
}

int main(void) {
    check_icy();
    check_playlist();

    /* plain Shoutcast title */
    check("StreamTitle='Deep Purple - Smoke On The Water';StreamUrl='';", "Deep Purple - Smoke On The Water");
    check("StreamTitle='';", "");
    check("StreamUrl='x';", NULL);

    /* Radio Comercial (Bauer Media), as sent on 2026-12-01, shortened */
    check("StreamTitle='<?xml version=\"1.0\" encoding=\"utf-8\"?><RadioInfo><Table><DB_ALBUM_ID>40591</DB_ALBUM_ID>"
          "<DB_ALBUM_NAME>My Body Isn't Ready</DB_ALBUM_NAME><DB_DALET_ARTIST_NAME>sombr</DB_DALET_ARTIST_NAME>"
          "<DB_DALET_TITLE_NAME>My Body Isn't Ready</DB_DALET_TITLE_NAME><DB_LEAD_ARTIST_NAME>sombr</DB_LEAD_ARTIST_NAME>"
          "<DB_RADIO_NAME>R\xc3\xa1" "dio Comercial</DB_RADIO_NAME><DB_SONG_NAME>My Body Isn't Ready</DB_SONG_NAME></Table>"
          "<AnimadorInfo><TITLE>R\xc3\xa1" "dio Comercial</TITLE></AnimadorInfo></RadioInfo>';"
          "StreamUrl='https://listenapi.planetradio.co.uk/api9.2/eventdata/433320943';",
          "sombr - My Body Isn't Ready");

    /* fallback tags and XML entities */
    check("StreamTitle='<RadioInfo><DB_LEAD_ARTIST_NAME>Simon &amp; Garfunkel</DB_LEAD_ARTIST_NAME>"
          "<DB_SONG_NAME>The Boxer</DB_SONG_NAME></RadioInfo>';", "Simon & Garfunkel - The Boxer");
    check("StreamTitle='<RadioInfo><DB_SONG_NAME>Jingle</DB_SONG_NAME></RadioInfo>';", "Jingle");

    /* XML we don't know: no markup on screen */
    check("StreamTitle='<?xml version=\"1.0\"?><Something><Else>1</Else></Something>';", "");

    /* Radio Comercial between songs, as sent on 2026-12-01 at 19:30 UTC: the slogan is the title */
    check("StreamTitle='<?xml version=\"1.0\" encoding=\"utf-8\"?><RadioInfo><Table><DB_DALET_TITLE_NAME>A melhor musica, sempre. "
          "Em casa, no carro, em todo o lado</DB_DALET_TITLE_NAME><DB_FK_SITE_ID>1</DB_FK_SITE_ID><DB_RADIO_NAME>R\xc3\xa1" "dio Comercial"
          "</DB_RADIO_NAME><DB_SONG_ID>0</DB_SONG_ID></Table><AnimadorInfo><TITLE>Wilson Honrado</TITLE><START_TIME_UTC>"
          "2026-12-01T19:00:00+00:00</START_TIME_UTC><IMAGE>/upload/2025/02/wilson1200-square.jpg</IMAGE><SHOW_NAME>Wilson Honrado"
          "</SHOW_NAME><SHOW_HOURS>19:00-22:00</SHOW_HOURS><SHOW_PANEL>1</SHOW_PANEL></AnimadorInfo></RadioInfo>';StreamUrl='x';",
          "A melhor musica, sempre. Em casa, no carro, em todo o lado");
    /* nothing playing, only the show */
    check("StreamTitle='<RadioInfo><Table><DB_SONG_ID>0</DB_SONG_ID></Table><AnimadorInfo><SHOW_NAME>Manh\xc3\xa3s da Comercial"
          "</SHOW_NAME><SHOW_HOURS>07:00-10:00</SHOW_HOURS></AnimadorInfo></RadioInfo>';", "Manh\xc3\xa3s da Comercial");

    /* other exporters: attributes, <name> under the element, CDATA, numeric entities, BOM and spaces */
    check("StreamTitle='<?xml version=\"1.0\"?><Schedule><Event><Song title=\"Smoke &amp; Mirrors\"><Artist name=\"Imagine Dragons\"/>"
          "</Song></Event></Schedule>';", "Imagine Dragons - Smoke & Mirrors");
    check("StreamTitle='<track id=\"5\" artist_id=\"77\"><name>Song</name><artist><name>Band</name></artist></track>';", "Band - Song");
    check("StreamTitle='<nowplaying><sched_time>1234</sched_time><artist><![CDATA[AC/DC & Co]]></artist>"
          "<title><![CDATA[Back In Black]]></title><duration>255</duration></nowplaying>';", "AC/DC & Co - Back In Black");
    check("StreamTitle='<a><artist>Jos&#233; Gonz&#xe1;lez</artist><title>Heart\n   beats </title></a>';",
          "Jos\xc3\xa9 Gonz\xc3\xa1lez - Heart beats");
    check("StreamTitle='\xef\xbb\xbf  <x><title>12345</title><title>http://a.b/c</title><title>Real</title></x>';", "Real");

    /* a tag after the closing quote belongs to another field */
    check("StreamTitle='<a></a>';StreamUrl='<DB_SONG_NAME>x</DB_SONG_NAME>';", "");

    puts("ok");
    return 0;
}
