/*
 * Host-side check for source/search.c (runs on a PC, not the 3DS).
 *
 *   gcc -Isource test/search_test.c source/search.c -o search_test && ./search_test
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "stations.h"

static Station st(Band b, float f, const char *name) {
    Station s;
    memset(&s, 0, sizeof s);
    s.band = b;
    s.freq = f;
    snprintf(s.name, sizeof s.name, "%s", name);
    return s;
}

#define YES(s, q) assert(station_matches(&(s), q))
#define NO(s, q)  assert(!station_matches(&(s), q))

int main(void) {
    Station rock = st(BAND_FM, 89.1f, "Radio Rock - 89,1 FM");
    Station rc   = st(BAND_FM, 98.1f, "RC FM 98,1");
    Station ml   = st(BAND_FM, 102.5f, "Mundo Livre FM Maringa 102.5");
    Station am   = st(BAND_AM, 1010.0f, "News Talk 1010");
    Station top  = st(BAND_FM, 100.0f, "Top 100 Hits");

    /* name */
    YES(rock, "rock");
    YES(rock, "ROCK");
    YES(rock, "radio rock");
    YES(ml, "livre maringa");          /* words in any order of appearance */
    YES(ml, "maringa livre");
    NO(rc, "rock");
    NO(rock, "rock maringa");          /* every word must match */

    /* frequency */
    YES(rock, "89.1");
    YES(rock, "89,1");
    YES(rock, "891");
    YES(rock, "89");
    YES(rock, "89.");
    NO(rock, "98");
    NO(rock, "89.5");
    NO(rc, "89.1");
    YES(ml, "102");
    YES(ml, "1025");
    YES(ml, "102.5");
    NO(ml, "102.3");
    YES(am, "1010");
    YES(am, "101");

    /* band words */
    YES(rock, "fm 89.1");
    YES(rock, "89.1 fm");
    YES(am, "am 1010");
    NO(am, "fm 1010");
    NO(rock, "am");

    /* a number can also be part of the name */
    YES(top, "100");
    YES(top, "top 100");

    /* blank query matches everything */
    YES(rock, "");
    YES(rock, "   ");

    puts("ok");
    return 0;
}
