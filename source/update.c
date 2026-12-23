/*
 * Meer Radio - updates itself from the GitHub releases
 *
 * HTTPS certificates aren't checked (the 3DS's are too old), so nothing downloaded is
 * trusted until update.txt's signature checks out against update_key.h and the file's
 * SHA-256 matches the one update.txt names. Only then is the CIA committed or the
 * .3dsx swapped in; anything else leaves the running copy as it was.
 */
#include <3ds.h>
#include <curl/curl.h>
#include <mbedtls/md.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include "manifest.h"
#include "update.h"
#include "update_key.h"

#ifndef APP_BUILD
#define APP_BUILD 0
#endif

#define RELEASES "https://github.com/Worrieddinosaur/MeerRadio3ds/releases"
/* AM refused curl's odd-sized pieces, so the CIA goes in whole blocks, as FBI does */
#define BLOCK (128 * 1024)

static volatile UpdState u_state = UPD_IDLE;
static volatile unsigned u_got, u_size, u_bps;   /* the install's download: bytes so far, file size, speed */
static u64 u_t0;                                  /* when its first bytes came */
static volatile bool u_cancel;
static char u_msg[64];
static Manifest u_man;
static bool u_cia;
static char u_path[256];

static void set(UpdState st, const char *msg) {
    snprintf(u_msg, sizeof u_msg, "%s", msg);
    __sync_synchronize();   /* the main thread reads the message and u_man once it sees the state */
    u_state = st;
}

static int xfer_cb(void *u, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ut, curl_off_t un) {
    (void)ut; (void)un;
    if (u && dltotal > 0) {   /* dltotal stays 0 on the redirect */
        u64 t = osGetTime();
        if (!u_size) u_t0 = t;
        else if (t > u_t0) u_bps = (unsigned)(dlnow * 1000 / (curl_off_t)(t - u_t0));
        u_got = (unsigned)dlnow;
        u_size = (unsigned)dltotal;
    }
    return u_cancel;
}

static int sockopt_cb(void *u, curl_socket_t fd, curlsocktype purpose) {
    (void)u;
    if (purpose == CURLSOCKTYPE_IPCXN) {
        /* soc:u defaults to a ~4 KB TCP window (~23 KB/s across a 180 ms ocean hop) */
        static const int rcv[] = { 128 * 1024, 65535, 32 * 1024 };
        for (size_t i = 0; i < sizeof rcv / sizeof rcv[0]; i++)
            if (setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcv[i], sizeof rcv[i]) == 0) break;
    }
    return CURL_SOCKOPT_OK;
}

static CURL *easy(const char *url, long timeout, bool progress) {
    CURL *c = curl_easy_init();
    if (!c) return NULL;
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "MeerRadio/1.0 (Nintendo 3DS)");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);   /* releases/... redirects to the file host */
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);   /* the signature is what's trusted */
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, timeout);
    if (progress) {
        curl_easy_setopt(c, CURLOPT_BUFFERSIZE, (long)BLOCK);
        curl_easy_setopt(c, CURLOPT_SOCKOPTFUNCTION, sockopt_cb);
    }
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, xfer_cb);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, progress ? (void *)1 : NULL);
    return c;
}

/* ------------------------------------------------------------ check --- */

typedef struct { char *d; size_t n, cap; } Mem;

static size_t mem_cb(char *p, size_t sz, size_t nm, void *u) {
    Mem *m = (Mem *)u;
    size_t L = sz * nm;
    if (m->n + L >= m->cap) return 0;   /* update.txt and update.sig are tiny */
    memcpy(m->d + m->n, p, L);
    m->n += L;
    m->d[m->n] = 0;
    return L;
}

static CURLcode fetch(const char *url, char *buf, size_t cap, size_t *n) {
    Mem m = { buf, 0, cap };
    buf[0] = 0;
    CURL *c = easy(url, 30, false);
    if (!c) return CURLE_FAILED_INIT;
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, mem_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &m);
    CURLcode rc = curl_easy_perform(c);
    curl_easy_cleanup(c);
    *n = m.n;
    return rc;
}

static void check_main(void *arg) {
    (void)arg;
    static char txt[1024];
    static unsigned char sig[256];
    size_t nt = 0, ns = 0;
    Manifest m;
    CURLcode rc = fetch(RELEASES "/latest/download/update.txt", txt, sizeof txt, &nt);
    if (rc == CURLE_OK) rc = fetch(RELEASES "/latest/download/update.sig", (char *)sig, sizeof sig, &ns);
    if (rc != CURLE_OK) {
        char s[64];
        snprintf(s, sizeof s, "no release info: %s", curl_easy_strerror(rc));
        set(UPD_LATEST, s);
    }
    else if (!manifest_signed(update_key, sizeof update_key, txt, nt, sig, ns))
        set(UPD_LATEST, "update.txt isn't signed by our key");   /* or a release came out between the two */
    else if (!manifest_parse(txt, &m))
        set(UPD_LATEST, "update.txt is malformed");
    else if (m.build <= APP_BUILD) {
        char s[64];
        snprintf(s, sizeof s, "up to date (build %d, latest %d)", APP_BUILD, m.build);
        set(UPD_LATEST, s);
    } else if (!u_cia && !u_path[0])
        set(UPD_LATEST, "newer build out, but this .3dsx's path is unknown");
    else {
        u_man = m;
        set(UPD_AVAILABLE, "");
    }
}

/* ---------------------------------------------------------- install --- */

typedef struct {
    Handle cia;
    FILE *f;
    u64 off;        /* CIA bytes AM has taken */
    u8 *buf;
    u32 n;          /* bytes waiting in buf */
    char err[64];   /* why AM refused a write */
    mbedtls_md_context_t md;
} Sink;

static bool cia_flush(Sink *s) {
    for (u32 done = 0; done < s->n; ) {
        u32 w = 0;
        Result r = FSFILE_Write(s->cia, &w, s->off + done, s->buf + done, s->n - done, 0);
        if (R_FAILED(r) || !w) {
            snprintf(s->err, sizeof s->err, "AM write %08lX at %llu (%lu of %lu)", r, s->off + done, w, s->n - done);
            return false;
        }
        done += w;
    }
    s->off += s->n;
    s->n = 0;
    return true;
}

static size_t sink_cb(char *p, size_t sz, size_t nm, void *u) {
    Sink *s = (Sink *)u;
    size_t L = sz * nm;
    if (u_cancel) return 0;
    if (s->f) {
        if (fwrite(p, 1, L, s->f) != L) return 0;
    } else {
        for (size_t i = 0; i < L; ) {
            u32 k = BLOCK - s->n < L - i ? BLOCK - s->n : L - i;
            memcpy(s->buf + s->n, p + i, k);
            s->n += k;
            i += k;
            if (s->n == BLOCK && !cia_flush(s)) return 0;
        }
    }
    mbedtls_md_update(&s->md, (const unsigned char *)p, L);
    return L;
}

static void fail(const char *what, Result r) {
    char s[64];
    snprintf(s, sizeof s, "%s (%08lX)", what, r);
    set(UPD_FAILED, s);
}

static void install_main(void *arg) {
    (void)arg;
    char url[192], tmp[sizeof u_path + 4], got[65];
    unsigned char h[32];
    Sink s = { 0 };
    Result r;
    snprintf(url, sizeof url, RELEASES "/download/%s/MeerRadio.%s", u_man.tag, u_cia ? "cia" : "3dsx");
    if (u_cia) {
        if (!(s.buf = malloc(BLOCK))) { set(UPD_FAILED, "out of memory"); return; }
        if (R_FAILED(r = amInit())) { free(s.buf); fail("the installer service is closed to the app", r); return; }
        if (R_FAILED(r = AM_StartCiaInstall(MEDIATYPE_SD, &s.cia))) { amExit(); free(s.buf); fail("couldn't start the install", r); return; }
    } else {
        snprintf(tmp, sizeof tmp, "%s.new", u_path);
        if (!(s.f = fopen(tmp, "wb"))) { set(UPD_FAILED, "couldn't write to the SD card"); return; }
    }
    mbedtls_md_init(&s.md);
    bool ok = mbedtls_md_setup(&s.md, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0) == 0 &&
              mbedtls_md_starts(&s.md) == 0;
    CURLcode rc = CURLE_FAILED_INIT;
    CURL *c = ok ? easy(url, 300, true) : NULL;
    if (c) {
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, sink_cb);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &s);
        rc = curl_easy_perform(c);
        curl_easy_cleanup(c);
    }
    if (rc == CURLE_OK && s.n && !cia_flush(&s)) rc = CURLE_WRITE_ERROR;   /* the last, partial block */
    ok = rc == CURLE_OK && mbedtls_md_finish(&s.md, h) == 0;
    mbedtls_md_free(&s.md);
    if (ok) {
        sha256_hex(h, got);
        ok = !strcasecmp(got, u_cia ? u_man.cia : u_man.tdsx);
    }
    const char *why = rc != CURLE_OK ? (u_cancel ? "cancelled" : s.err[0] ? s.err : curl_easy_strerror(rc))
                    : ok ? "" : "the download doesn't match update.txt";
    if (u_cia) {
        if (ok && R_FAILED(r = AM_FinishCiaInstall(s.cia))) {
            ok = false;
            snprintf(s.err, sizeof s.err, "the system refused the CIA (%08lX)", r);
            why = s.err;
        } else if (!ok) AM_CancelCIAInstall(s.cia);
        amExit();
        free(s.buf);
    } else {
        if (fclose(s.f) != 0 && ok) { ok = false; why = "couldn't write to the SD card"; }
        /* the SD card's rename won't replace a file */
        if (ok && (remove(u_path) != 0 || rename(tmp, u_path) != 0)) { ok = false; why = "couldn't replace the .3dsx"; }
        if (!ok) remove(tmp);
    }
    set(ok ? UPD_DONE : UPD_FAILED, why);
}

/* ---------------------------------------------------------------------- */

static bool start(ThreadFunc fn, int offset) {
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    prio += offset;
    if (prio < 0x18) prio = 0x18;
    if (prio > 0x3F) prio = 0x3F;
    return threadCreate(fn, NULL, 256 * 1024, prio, -2, true) != NULL;
}

void update_check(bool cia, const char *path) {
    if (u_state != UPD_IDLE && u_state != UPD_LATEST && u_state != UPD_FAILED) return;
    u_cia = cia;
    u_path[0] = 0;
    /* only a .3dsx on the SD card can be swapped (not one sent over 3dslink) */
    if (!cia && path && !strncmp(path, "sdmc:/", 6) && strlen(path) < sizeof u_path - 4)
        snprintf(u_path, sizeof u_path, "%s", path);
    u_state = UPD_CHECKING;
    if (!start(check_main, 2)) set(UPD_LATEST, "couldn't start the check");
}

void update_install(void) {
    if (u_state != UPD_AVAILABLE) return;
    u_got = u_size = u_bps = 0;
    u_state = UPD_INSTALLING;
    if (!start(install_main, 0)) set(UPD_FAILED, "couldn't start the download");
}

void update_cancel(void) { u_cancel = true; }
UpdState update_state(void) { return u_state; }
bool update_busy(void) { return u_state == UPD_CHECKING || u_state == UPD_INSTALLING; }
void update_bytes(unsigned *got, unsigned *size, unsigned *bps) { *got = u_got; *size = u_size; *bps = u_bps; }
const char *update_tag(void) { return u_man.tag; }
const char *update_msg(void) { return u_msg; }
