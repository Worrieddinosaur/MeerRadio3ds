/*
 * Host-side check for the SCAN in source/stations.c: progress bar and status text,
 * frequencies in names, dead servers, a scan that finishes after the country was changed, the saved
 * scan of each country and favourites kept across countries (runs in a temp dir holding a fake sdmc:/3ds/MeerRadio).
 *
 *   gcc -D_GNU_SOURCE -Itest/stub -Isource test/scan_test.c source/stations.c source/meta.c -lm -o scan_test && ./scan_test
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "stations.h"

const char *g_list, *g_count;
int g_dead, g_requests;
static int last_pct, cancel_at = -1, chunks;
static char last_dl[96];

void on_chunk(void) {
    if (++chunks == cancel_at) scan_cancel();
    int p = scan_progress();
    assert(p >= last_pct && p <= 90);   /* never goes back; the download stays below the reading part */
    last_pct = p;
    if (!strncmp(scan_msg(), "Downloading list:", 17)) strcpy(last_dl, scan_msg());
}

static int scan(const char *country, const char *count, int dead) {
    g_count = count; g_dead = dead; last_pct = 0; last_dl[0] = 0;
    snprintf(g_set.country, sizeof g_set.country, "%s", country);
    scan_start();
    assert(scan_state() == SCAN_DONE && scan_progress() == 100);
    return scan_collect();
}

/* n stations shaped like radio-browser's JSON; every other one has a frequency in its name */
static void build(char *list, int n) {
    size_t o = 0;
    o += (size_t)sprintf(list + o, "[");
    for (int i = 0; i < n; i++)
        o += (size_t)sprintf(list + o, "%s{\"changeuuid\":\"c%d\",\"stationuuid\":\"s%d\",\"serveruuid\":null,\"name\":\"%c%c Radio%s\","
                             "\"url\":\"http://h/%d\",\"url_resolved\":\"http://h/%d\",\"homepage\":\"\",\"tags\":\"pop\",\"countrycode\":\"BR\","
                             "\"codec\":\"%s\",\"bitrate\":128,\"hls\":0,\"lastcheckok\":1}",
                             i ? "," : "", i, i, 'A' + i / 26, 'A' + i % 26, i % 2 ? "" : " 98.1 FM", i, i, i % 3 ? "MP3" : "AAC+");
    sprintf(list + o, "]");
}

static bool load(const char *country) {
    snprintf(g_set.country, sizeof g_set.country, "%s", country);
    return scan_load();
}

int main(void) {
    /* station names: frequencies the scan keeps, and numbers that only look like one */
    Band b; float fr;
    assert(parse_freq("Mundo Livre FM Maringa 102.5", &b, &fr) && b == BAND_FM && fr == 102.5f);
    assert(parse_freq("Shonan Beach FM 78.9", &b, &fr) && b == BAND_FM && fr == 78.9f);    /* Japan */
    assert(parse_freq("83.4MHz FMSETAGAYA", &b, &fr) && fr == 83.4f);
    assert(parse_freq("Radio Record 77,1 FM", &b, &fr) && fr == 77.1f);                  /* Brazil, extended band */
    assert(!parse_freq("FM 80", &b, &fr) && !parse_freq("181.FM - 80's HairBand", &b, &fr));
    assert(!parse_freq("Radio 80.5", &b, &fr));                                         /* below 87.5 needs FM/MHz */

    char dir[] = "/tmp/scan_test_XXXXXX";
    assert(mkdtemp(dir) && !chdir(dir));
    mkdir("sdmc:", 0777); mkdir("sdmc:/3ds", 0777); mkdir("sdmc:/3ds/MeerRadio", 0777);

    static char list[600 * 400];
    build(list, 600);
    g_list = list;

    assert(scan("BR", "[{\"name\":\"BR\",\"stationcount\":1604}]", 0) == 300);
    assert(!strcmp(last_dl, "Downloading list: 600 of 1000") && last_pct == 5 + 85 * 600 / 1000);
    assert(scan("BR", "[{\"name\":\"BR\",\"stationcount\":600}]", 0) == 300);
    assert(!strcmp(last_dl, "Downloading list: 600 of 600") && last_pct == 90);
    assert(scan("BR", "[{\"name\":\"BR\",\"stationcount\":450}]", 0) == 300);   /* more than announced: capped */
    assert(!strcmp(last_dl, "Downloading list: 450 of 450"));
    assert(scan("BR", NULL, 0) == 300);                                         /* no count: assumes 1000 */
    assert(scan("BR", "[{\"name\":\"BR\",\"stationcount\":600}]", 3) == 300);  /* three dead servers */
    assert(!strcmp(last_dl, "Downloading list: 600 of 600"));
    assert(g_nst == 300);

    /* closing the app mid-scan: the scan gives up at the next chunk */
    last_pct = 0; chunks = 0; cancel_at = 20;
    scan_start();
    assert(scan_state() == SCAN_FAILED && chunks == 20);
    assert(scan_collect() == 0 && g_nst == 300);   /* a failed scan keeps the list ... */
    cancel_at = -1;
    assert(load("BR") && g_nst == 300);              /* ... and the saved file */

    /* switching country: a country never scanned has nothing, one scanned before needs no download */
    station_toggle_fav(7);
    char fav_url[384];
    strcpy(fav_url, g_st[7].url);
    int req = g_requests;
    assert(!load("PT") && g_nst == 1);                     /* only the favourite stays, */
    assert(g_st[0].fav && !strcmp(g_st[0].country, "BR") && !station_shows(0));   /* out of PT's FM/AM lists */
    assert(load("br") && g_nst == 300 && g_requests == req);
    int f = station_find_url(fav_url);
    assert(f >= 0 && g_st[f].fav && g_st[f].scanned);

    /* the tuned station stays known when its country's list is swapped out, but out of the lists */
    snprintf(g_set.last, sizeof g_set.last, "%s", g_st[8].url);
    assert(!load("PT") && g_nst == 2);
    int tuned = station_find_url(g_set.last);
    assert(tuned >= 0 && !g_st[tuned].fav && !station_shows(tuned));
    assert(load("BR") && g_nst == 300);
    g_set.last[0] = 0;

    /* country changed while the scan ran: not shown, but saved for the country it was for */
    last_pct = 0;
    snprintf(g_set.country, sizeof g_set.country, "PT");
    scan_start();
    assert(load("BR") && g_nst == 300);
    assert(scan_collect() == -1 && g_nst == 300 && scan_state() == SCAN_IDLE);
    req = g_requests;
    /* PT lists the same streams here: its own copy of the BR favourite shows too */
    assert(load("PT") && g_nst == 301 && g_requests == req);

    /* SCAN downloads again and replaces the saved list */
    build(list, 100);
    assert(scan("PT", NULL, 0) == 49 && g_nst == 51);   /* PT's copy of the favourite was kept, not re-added */
    assert(load("BR") && g_nst == 301);                  /* 300 + PT's copy, kept as a favourite */
    assert(load("PT") && g_nst == 51);

    /* next start: favourites are saved whole, so one from another country comes back with it */
    int pt_fav = g_nst - 1;
    char pt_url[384];
    strcpy(pt_url, g_st[pt_fav].url);
    station_toggle_fav(pt_fav);
    stations_init();
    f = station_find_url(fav_url);
    int p = station_find_url(pt_url);
    assert(f >= 0 && g_st[f].fav && g_st[f].scanned && !strcmp(g_st[f].country, "BR"));
    assert(p >= 0 && g_st[p].fav && !strcmp(g_st[p].country, "PT"));
    int base = g_nst;
    assert(load("PT") && g_nst == base + 49);            /* PT's copy of its favourite isn't loaded twice */

    /* older versions saved a favourite as a bare URL: it gets its station line once that is loaded */
    FILE *sf = fopen("sdmc:/3ds/MeerRadio/settings.txt", "w");
    fprintf(sf, "country=BR\nfav=%s\n", fav_url);
    fclose(sf);
    stations_init();
    assert(station_find_url(fav_url) < 0);
    assert(load("BR") && g_st[station_find_url(fav_url)].fav);
    settings_save();
    char saved[2048] = "";
    sf = fopen("sdmc:/3ds/MeerRadio/settings.txt", "r");
    fread(saved, 1, sizeof saved - 1, sf);
    fclose(sf);
    assert(strstr(saved, "fav=FM|98.1|") && strstr(saved, "|BR\n"));
    assert(access("sdmc:/3ds/MeerRadio/settings.txt.tmp", F_OK) != 0);   /* swapped in, nothing left aside */

    /* power cut between removing the old file and renaming the new one: the new one is read */
    assert(!rename("sdmc:/3ds/MeerRadio/settings.txt", "sdmc:/3ds/MeerRadio/settings.txt.tmp"));
    stations_init();
    assert(load("BR"));
    f = station_find_url(fav_url);
    assert(f >= 0 && g_st[f].fav);

    /* http:// scan entry with a stripped CJK name doesn't duplicate an https:// preset */
    g_list = "[{\"stationuuid\":\"kp1\",\"name\":\"\\ud3c9\\uc591FM105.2\","
             "\"url_resolved\":\"http://listen7.myradio24.com/69366/\","
             "\"tags\":\"105.2 fm\",\"codec\":\"MP3\",\"hls\":0}]";
    assert(scan("KP", NULL, 0) == 0);
    int kp_shown = 0;
    for (int i = 0; i < g_nst; i++) if (station_shows(i)) kp_shown++;
    assert(kp_shown == 1);

    char rm[64];
    snprintf(rm, sizeof rm, "rm -rf %s", dir);
    assert(!chdir("/") && !system(rm));
    puts("ok");
    return 0;
}
