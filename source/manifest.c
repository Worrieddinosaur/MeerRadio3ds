/*
 * Meer Radio - the signed note that tells the app about a new release
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mbedtls/md.h>
#include <mbedtls/pk.h>
#include "manifest.h"

static bool is_hash(const char *s) {
    for (int i = 0; i < 64; i++) if (!isxdigit((unsigned char)s[i])) return false;
    return s[64] == 0;
}

bool manifest_parse(const char *text, Manifest *m) {
    memset(m, 0, sizeof *m);
    for (const char *p = text; *p; ) {
        const char *e = p + strcspn(p, "\r\n");
        char line[128];
        size_t n = (size_t)(e - p);
        if (n < sizeof line) {
            memcpy(line, p, n);
            line[n] = 0;
            char *v = strchr(line, '=');
            if (v) {
                *v++ = 0;
                size_t vl = strlen(v);
                if (!strcmp(line, "build")) {
                    char *end;
                    long b = strtol(v, &end, 10);
                    if (*v && !*end && b > 0 && b < 1000000) m->build = (int)b;
                }
                else if (!strcmp(line, "tag") && vl < sizeof m->tag) memcpy(m->tag, v, vl + 1);
                else if (!strcmp(line, "cia") && vl == 64) memcpy(m->cia, v, 65);
                else if (!strcmp(line, "3dsx") && vl == 64) memcpy(m->tdsx, v, 65);
            }
        }
        p = e + strspn(e, "\r\n");
    }
    if (m->build <= 0 || !m->tag[0] || !is_hash(m->cia) || !is_hash(m->tdsx)) return false;
    for (const char *c = m->tag; *c; c++)   /* it goes into a URL */
        if (!isalnum((unsigned char)*c) && !strchr("._-", *c)) return false;
    return true;
}

bool manifest_signed(const unsigned char *key, size_t keylen, const void *data, size_t n,
                     const unsigned char *sig, size_t siglen) {
    unsigned char h[32];
    const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (!md || mbedtls_md(md, (const unsigned char *)data, n, h) != 0) return false;
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    bool ok = mbedtls_pk_parse_public_key(&pk, key, keylen) == 0 &&
              mbedtls_pk_can_do(&pk, MBEDTLS_PK_ECDSA) &&
              mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, h, sizeof h, sig, siglen) == 0;
    mbedtls_pk_free(&pk);
    return ok;
}

void sha256_hex(const unsigned char d[32], char out[65]) {
    for (int i = 0; i < 32; i++) sprintf(out + 2 * i, "%02x", d[i]);
}
