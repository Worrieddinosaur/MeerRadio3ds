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
#include "manifest.h"
#include "update.h"
#include "update_key.h"

#ifndef APP_BUILD
#define APP_BUILD 0
#endif

#define RELEASES "https://github.com/Worrieddinosaur/MeerRadio3ds/releases"

static volatile UpdState u_state = UPD_IDLE;
static volatile int u_pct;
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
    if (u && dltotal > 0) u_pct = (int)(dlnow * 100 / dltotal);
    return u_cancel;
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
    u64 off;
    mbedtls_md_context_t md;
} Sink;

static size_t sink_cb(char *p, size_t sz, size_t nm, void *u) {
    Sink *s = (Sink *)u;
    size_t L = sz * nm;
    if (u_cancel) return 0;
    if (s->f) {
        if (fwrite(p, 1, L, s->f) != L) return 0;
    } else {
        u32 w = 0;
        if (R_FAILED(FSFILE_Write(s->cia, &w, s->off, p, (u32)L, 0)) || w != L) return 0;
    }
    s->off += L;
    mbedtls_md_update(&s->md, (const unsigned char *)p, L);
    return L;
}

static void install_main(void *arg) {
    (void)arg;
    char url[192], tmp[sizeof u_path + 4], got[65];
    unsigned char h[32];
    Sink s = { 0 };
    snprintf(url, sizeof url, RELEASES "/download/%s/MeerRadio.%s", u_man.tag, u_cia ? "cia" : "3dsx");
    if (u_cia) {
        if (R_FAILED(amInit())) { set(UPD_FAILED, "the installer service is closed to the app"); return; }
        if (R_FAILED(AM_StartCiaInstall(MEDIATYPE_SD, &s.cia))) { amExit(); set(UPD_FAILED, "couldn't start the install"); return; }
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
    ok = rc == CURLE_OK && mbedtls_md_finish(&s.md, h) == 0;
    mbedtls_md_free(&s.md);
    if (ok) {
        sha256_hex(h, got);
        ok = !strcasecmp(got, u_cia ? u_man.cia : u_man.tdsx);
    }
    const char *why = rc != CURLE_OK ? (u_cancel ? "cancelled" : curl_easy_strerror(rc))
                    : ok ? "" : "the download doesn't match update.txt";
    if (u_cia) {
        if (ok && R_FAILED(AM_FinishCiaInstall(s.cia))) { ok = false; why = "the system refused the CIA"; }
        else if (!ok) AM_CancelCIAInstall(s.cia);
        amExit();
    } else {
        if (fclose(s.f) != 0 && ok) { ok = false; why = "couldn't write to the SD card"; }
        /* the SD card's rename won't replace a file */
        if (ok && (remove(u_path) != 0 || rename(tmp, u_path) != 0)) { ok = false; why = "couldn't replace the .3dsx"; }
        if (!ok) remove(tmp);
    }
    set(ok ? UPD_DONE : UPD_FAILED, why);
}

/* ---------------------------------------------------------------------- */

static bool start(ThreadFunc fn) {
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    return threadCreate(fn, NULL, 256 * 1024, prio + 2 > 0x3F ? 0x3F : prio + 2, -2, true) != NULL;
}

void update_check(bool cia, const char *path) {
    if (u_state != UPD_IDLE) return;
    u_cia = cia;
    /* only a .3dsx on the SD card can be swapped (not one sent over 3dslink) */
    if (!cia && path && !strncmp(path, "sdmc:/", 6) && strlen(path) < sizeof u_path - 4)
        snprintf(u_path, sizeof u_path, "%s", path);
    u_state = UPD_CHECKING;
    if (!start(check_main)) set(UPD_LATEST, "couldn't start the check");
}

void update_install(void) {
    if (u_state != UPD_AVAILABLE) return;
    u_pct = 0;
    u_state = UPD_INSTALLING;
    if (!start(install_main)) set(UPD_FAILED, "couldn't start the download");
}

void update_cancel(void) { u_cancel = true; }
UpdState update_state(void) { return u_state; }
bool update_busy(void) { return u_state == UPD_CHECKING || u_state == UPD_INSTALLING; }
int update_progress(void) { return u_pct; }
const char *update_tag(void) { return u_man.tag; }
const char *update_msg(void) { return u_msg; }
