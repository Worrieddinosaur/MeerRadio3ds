/* fake libcurl for test/scan_test.c: serves a station count and a list from memory in small chunks */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef int CURLcode;
typedef long long curl_off_t;
typedef struct { size_t (*cb)(char *, size_t, size_t, void *); void *ud; const char *url; } CURL;
enum { CURLE_OK = 0, CURLE_FAILED_INIT = 2, CURLE_COULDNT_CONNECT = 7, CURLE_WRITE_ERROR = 23 };
enum { CURLOPT_URL, CURLOPT_USERAGENT, CURLOPT_FOLLOWLOCATION, CURLOPT_NOSIGNAL, CURLOPT_SSL_VERIFYPEER, CURLOPT_SSL_VERIFYHOST,
       CURLOPT_ACCEPT_ENCODING, CURLOPT_CONNECTTIMEOUT, CURLOPT_TIMEOUT, CURLOPT_WRITEFUNCTION, CURLOPT_WRITEDATA, CURLINFO_RESPONSE_CODE,
       CURLOPT_NOPROGRESS, CURLOPT_XFERINFOFUNCTION };
extern const char *g_list, *g_count;   /* response bodies; g_count NULL = empty answer */
extern int g_dead;                     /* servers that refuse to connect before one answers */
extern int g_requests;                 /* every request made, answered or not */
void on_chunk(void);                   /* called after every chunk of the list */
static inline CURL *curl_easy_init(void) { return (CURL *)calloc(1, sizeof(CURL)); }
#define curl_easy_setopt(c, o, v) \
    ((o) == CURLOPT_WRITEFUNCTION ? (void)((c)->cb = (void *)(v)) : \
     (o) == CURLOPT_WRITEDATA ? (void)((c)->ud = (void *)(v)) : \
     (o) == CURLOPT_URL ? (void)((c)->url = (const char *)(uintptr_t)(v)) : (void)0)
static inline CURLcode curl_easy_perform(CURL *c) {
    static const char *hosts[] = { "all.", "de1.", "nl1.", "at1." };
    g_requests++;
    for (int i = 0; i < g_dead; i++) if (strstr(c->url, hosts[i])) return CURLE_COULDNT_CONNECT;
    if (strstr(c->url, "countrycodes")) { if (g_count) c->cb((char *)g_count, 1, strlen(g_count), c->ud); return CURLE_OK; }
    for (size_t o = 0, n = strlen(g_list); o < n; o += 777) {
        size_t k = n - o < 777 ? n - o : 777;
        if (c->cb((char *)g_list + o, 1, k, c->ud) != k) return CURLE_WRITE_ERROR;   /* like curl: short write aborts */
        on_chunk();
    }
    return CURLE_OK;
}
#define curl_easy_getinfo(c, i, p) (*(p) = 200)
static inline void curl_easy_cleanup(CURL *c) { free(c); }
static inline const char *curl_easy_strerror(CURLcode c) { (void)c; return "stub"; }
