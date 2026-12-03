/*
 * Host-side check for source/meta.c (runs on a PC, not the 3DS).
 *
 *   gcc -Isource test/meta_test.c source/meta.c -o meta_test && ./meta_test
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "meta.h"

static void check(const char *meta, const char *want) {
    char t[256] = "unchanged";
    bool ok = icy_title(meta, t, sizeof t);
    if (!want) { assert(!ok && !strcmp(t, "unchanged")); return; }
    if (!ok || strcmp(t, want)) { printf("got \"%s\", want \"%s\"\n", t, want); assert(0); }
}

int main(void) {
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
