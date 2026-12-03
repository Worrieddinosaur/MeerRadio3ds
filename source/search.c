/*
 * Meer Radio - station search
 *
 * Every word of the query has to match:
 *   "fm" / "am"   the band
 *   a number      the frequency, from its first digits: "89" finds 89.1 and 89.5,
 *                 "89.1", "89,1" and "891" find 89.1. It may also be part of the name.
 *   other words   part of the name, ignoring case
 * The query is expected in plain ASCII, like station names (see fold_ascii).
 */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "stations.h"

static bool is_number(const char *w) {
    bool digit = false;
    for (; *w; w++) {
        if (isdigit((unsigned char)*w)) digit = true;
        else if (*w != '.' && *w != ',') return false;
    }
    return digit;
}

static bool name_has(const char *name, const char *w) {
    size_t n = strlen(w);
    for (const char *p = name; *p; p++)
        if (!strncasecmp(p, w, n)) return true;
    return false;
}

static bool freq_starts_with(const Station *s, const char *w) {
    char f[16], nodot[16], q[64];
    if (s->band == BAND_FM) snprintf(f, sizeof f, "%.1f", s->freq);
    else snprintf(f, sizeof f, "%d", (int)(s->freq + 0.5f));
    size_t j = 0;
    for (const char *p = f; *p; p++) if (*p != '.') nodot[j++] = *p;
    nodot[j] = 0;
    snprintf(q, sizeof q, "%s", w);
    for (char *p = q; *p; p++) if (*p == ',') *p = '.';
    const char *target = strchr(q, '.') ? f : nodot;   /* "891" is compared without the dot */
    return !strncmp(target, q, strlen(q));
}

static bool word_matches(const Station *s, const char *w) {
    if (!strcasecmp(w, "fm")) return s->band == BAND_FM;
    if (!strcasecmp(w, "am")) return s->band == BAND_AM;
    if (is_number(w) && freq_starts_with(s, w)) return true;
    return name_has(s->name, w);
}

bool station_matches(const Station *s, const char *query) {
    const char *p = query;
    for (;;) {
        while (*p == ' ') p++;
        if (!*p) return true;
        char w[64];
        size_t n = 0;
        while (*p && *p != ' ') {
            if (n + 1 < sizeof w) w[n++] = *p;
            p++;
        }
        w[n] = 0;
        if (!word_matches(s, w)) return false;
    }
}
