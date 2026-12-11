/*
 * Meer Radio - ICY metadata (song titles) and playlists
 *
 * Most stations send StreamTitle='Artist - Song'. Some put an XML document there
 * instead (Bauer Media's Radio Comercial, SAM/WideOrbit/Zetta style exports...).
 * For those, artist and song are picked by tag or attribute name: anything named
 * like ARTIST, TITLE/SONG/TRACK, or SHOW/PROGRAM, skipping ids, times, urls etc.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "meta.h"

typedef struct { char artist[96], song[128], show[96]; } Info;
typedef struct { const char *s; size_t n; } Span;

/* what a tag or attribute name holds: 'a'rtist, 's'ong, 'p'rogram, or 0 */
static int classify(Span name) {
    static const char *const skip[] = { "ALBUM", "RADIO", "STATION", "URL", "LINK", "IMAGE", "IMG", "COVER", "PIC",
                                        "TIME", "DATE", "DURATION", "LENGTH", "TYPE", "HOUR" };
    static const struct { const char *w; char k; } kinds[] = {
        { "ARTIST", 'a' }, { "AUTHOR", 'a' }, { "PERFORMER", 'a' }, { "SINGER", 'a' }, { "INTERPRET", 'a' },
        { "TITLE", 's' }, { "SONG", 's' }, { "TRACK", 's' }, { "MUSIC", 's' },
        { "SHOW", 'p' }, { "PROGRAM", 'p' }, { "PRESENTER", 'p' }, { "ANIMADOR", 'p' } };
    char u[48];
    if (!name.n || name.n >= sizeof u) return 0;
    for (size_t i = 0; i < name.n; i++) u[i] = (char)toupper((unsigned char)name.s[i]);
    u[name.n] = 0;
    if (name.n >= 2 && !strcmp(u + name.n - 2, "ID")) return 0;
    for (size_t i = 0; i < sizeof skip / sizeof skip[0]; i++)
        if (strstr(u, skip[i])) return 0;
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++)
        if (strstr(u, kinds[i].w)) return kinds[i].k;
    return 0;
}

static bool is_name(Span s, const char *w) { return s.n == strlen(w) && !strncasecmp(s.s, w, s.n); }

void put_utf8(char *out, size_t *o, size_t n, unsigned cp) {
    char b[4];
    size_t k;
    if (cp < 0x80) { b[0] = (char)cp; k = 1; }
    else if (cp < 0x800) { b[0] = (char)(0xC0 | (cp >> 6)); b[1] = (char)(0x80 | (cp & 0x3F)); k = 2; }
    else { b[0] = (char)(0xE0 | ((cp >> 12) & 0x0F)); b[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); b[2] = (char)(0x80 | (cp & 0x3F)); k = 3; }
    if (*o + k < n) { memcpy(out + *o, b, k); *o += k; }
}

/* text into out: entities decoded (unless CDATA), whitespace collapsed and trimmed */
static void decode(Span v, bool raw, char *out, size_t n) {
    static const char *ent[][2] = { {"&amp;", "&"}, {"&apos;", "'"}, {"&quot;", "\""}, {"&lt;", "<"}, {"&gt;", ">"} };
    size_t o = 0;
    for (const char *r = v.s, *e = v.s + v.n; r < e;) {
        unsigned char c = (unsigned char)*r;
        if (!raw && c == '&') {
            if (r + 2 < e && r[1] == '#') {
                char *end;
                unsigned long cp = (r[2] == 'x' || r[2] == 'X') ? strtoul(r + 3, &end, 16) : strtoul(r + 2, &end, 10);
                if (end < e && *end == ';' && cp && cp < 0x10000) { put_utf8(out, &o, n, (unsigned)cp); r = end + 1; continue; }
            }
            size_t i = 0;
            for (; i < sizeof ent / sizeof ent[0]; i++) {
                size_t L = strlen(ent[i][0]);
                if ((size_t)(e - r) >= L && !strncmp(r, ent[i][0], L)) { if (o + 1 < n) out[o++] = ent[i][1][0]; r += L; break; }
            }
            if (i < sizeof ent / sizeof ent[0]) continue;
        }
        if (isspace(c)) { if (o && out[o - 1] != ' ' && o + 1 < n) out[o++] = ' '; r++; continue; }
        if (o + 1 < n) out[o++] = (char)c;
        r++;
    }
    while (o && out[o - 1] == ' ') o--;
    out[o] = 0;
}

/* first useful value of each kind wins; numbers, links and blanks don't count */
static void take(Info *in, int kind, Span v, bool raw) {
    char *dst = kind == 'a' ? in->artist : kind == 's' ? in->song : kind == 'p' ? in->show : NULL;
    size_t cap = kind == 'a' ? sizeof in->artist : kind == 's' ? sizeof in->song : sizeof in->show;
    if (!dst || dst[0]) return;
    decode(v, raw, dst, cap);
    bool letter = false;
    for (const unsigned char *q = (const unsigned char *)dst; *q; q++) if (isalpha(*q) || *q >= 0x80) { letter = true; break; }
    if (!letter || !strncasecmp(dst, "http", 4) || dst[0] == '/') dst[0] = 0;
}

/* a value under a generic name (<name>, name="...") counts as whatever its element is */
static int kind_of(Span name, Span elem) {
    int k = classify(name);
    if (!k && (is_name(name, "name") || is_name(name, "value") || is_name(name, "text"))) k = classify(elem);
    return k;
}

static const char *find(const char *s, const char *e, const char *pat) {
    size_t L = strlen(pat);
    for (; s + L <= e; s++) if (!memcmp(s, pat, L)) return s;
    return NULL;
}

static void parse_xml(const char *q, const char *e, Info *in) {
    Span stack[16];
    int depth = 0;
    while (q < e) {
        if (*q != '<') {
            const char *t = q;
            while (q < e && *q != '<') q++;
            if (depth) take(in, kind_of(stack[depth - 1], depth > 1 ? stack[depth - 2] : (Span){0}), (Span){ t, (size_t)(q - t) }, false);
            continue;
        }
        if (e - q >= 9 && !memcmp(q, "<![CDATA[", 9)) {
            const char *z = find(q + 9, e, "]]>");
            if (!z) return;
            if (depth) take(in, kind_of(stack[depth - 1], depth > 1 ? stack[depth - 2] : (Span){0}), (Span){ q + 9, (size_t)(z - q - 9) }, true);
            q = z + 3;
            continue;
        }
        if (q + 1 < e && (q[1] == '?' || q[1] == '!' || q[1] == '/')) {
            if (q[1] == '/' && depth) depth--;
            while (q < e && *q != '>') q++;
            q++;
            continue;
        }
        /* start tag: name, then attributes */
        Span el = { ++q, 0 };
        while (q < e && !isspace((unsigned char)*q) && *q != '>' && *q != '/') q++;
        el.n = (size_t)(q - el.s);
        bool closed = false;
        while (q < e && *q != '>') {
            if (*q == '/') { closed = true; q++; continue; }
            if (isspace((unsigned char)*q)) { q++; continue; }
            Span an = { q, 0 };
            while (q < e && *q != '=' && *q != '>' && *q != '/' && !isspace((unsigned char)*q)) q++;
            an.n = (size_t)(q - an.s);
            while (q < e && isspace((unsigned char)*q)) q++;
            if (q >= e || *q != '=') continue;
            q++;
            while (q < e && isspace((unsigned char)*q)) q++;
            if (q >= e || (*q != '"' && *q != '\'')) continue;
            char quote = *q++;
            const char *v = q;
            while (q < e && *q != quote) q++;
            take(in, kind_of(an, el), (Span){ v, (size_t)(q - v) }, false);
            if (q < e) q++;
        }
        q++;
        if (!closed && depth < (int)(sizeof stack / sizeof stack[0])) stack[depth++] = el;
    }
}

bool icy_title(const char *meta, char *out, size_t n) {
    const char *p = strstr(meta, "StreamTitle='");
    if (!p) return false;
    p += 13;
    const char *e = strstr(p, "';");
    if (!e) e = p + strlen(p);

    const char *x = p;
    if (e - x >= 3 && !memcmp(x, "\xEF\xBB\xBF", 3)) x += 3;
    while (x < e && isspace((unsigned char)*x)) x++;
    if (x < e && *x == '<') {
        Info in = { "", "", "" };
        parse_xml(x, e, &in);
        /* unknown XML gives an empty title (the app shows "On air"), never raw markup */
        if (in.artist[0] && in.song[0]) snprintf(out, n, "%s - %s", in.artist, in.song);
        else snprintf(out, n, "%s", in.song[0] ? in.song : in.artist[0] ? in.artist : in.show);
        return true;
    }
    size_t k = (size_t)(e - p);
    if (k >= n) k = n - 1;
    memcpy(out, p, k);
    out[k] = 0;
    return true;
}

void icy_start(IcySplit *c, int metaint) {
    c->metaint = metaint > 0 ? metaint : 0;
    c->state = 0;
    c->audio_left = (size_t)c->metaint;
}

bool icy_split(IcySplit *c, const unsigned char *d, size_t n,
               bool (*audio)(void *u, const unsigned char *p, size_t n),
               void (*meta)(void *u, const char *block), void *u) {
    if (!c->metaint) return audio(u, d, n);
    size_t i = 0;
    while (i < n) {
        if (c->state == 0) {
            size_t k = n - i;
            if (k > c->audio_left) k = c->audio_left;
            if (k && !audio(u, d + i, k)) return false;
            i += k;
            c->audio_left -= k;
            if (c->audio_left == 0) c->state = 1;
        } else if (c->state == 1) {
            size_t len = (size_t)d[i++] * 16;
            if (len == 0) {
                c->audio_left = (size_t)c->metaint;
                c->state = 0;
            } else {
                c->meta_left = len;
                c->meta_pos = 0;
                c->state = 2;
            }
        } else {
            size_t k = n - i;
            if (k > c->meta_left) k = c->meta_left;
            memcpy(c->meta + c->meta_pos, d + i, k);   /* fits: 255 x 16 < sizeof meta */
            c->meta_pos += k;
            c->meta_left -= k;
            i += k;
            if (c->meta_left == 0) {
                c->meta[c->meta_pos] = 0;
                meta(u, c->meta);
                c->audio_left = (size_t)c->metaint;
                c->state = 0;
            }
        }
    }
    return true;
}

int parse_playlist(const char *pl, char *out, size_t outn) {
    if (!pl) return 0;
    if (strstr(pl, "#EXT-X-")) return 2;
    const char *p = pl;
    while (*p) {
        const char *e = p;
        while (*e && *e != '\n' && *e != '\r') e++;
        char line[600];
        size_t n = (size_t)(e - p);
        if (n >= sizeof line) n = sizeof line - 1;
        memcpy(line, p, n);
        line[n] = 0;
        char *v = line;
        while (*v == ' ' || *v == '\t') v++;
        if (!strncasecmp(v, "file", 4)) {          /* .pls: File1=http://... */
            char *eq = strchr(v, '=');
            if (eq) v = eq + 1;
        }
        if (!strncasecmp(v, "http://", 7) || !strncasecmp(v, "https://", 8)) {
            size_t L = strlen(v);
            while (L && (v[L - 1] == ' ' || v[L - 1] == '\t')) v[--L] = 0;
            snprintf(out, outn, "%s", v);
            return 1;
        }
        p = e;
        while (*p == '\n' || *p == '\r') p++;
    }
    return 0;
}
