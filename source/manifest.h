#pragma once
#include <stdbool.h>
#include <stddef.h>

/* update.txt, published with each release by the GitHub Action:
 *   build=12
 *   tag=v1.0.12
 *   cia=<SHA-256 of MeerRadio.cia, 64 hex digits>
 *   3dsx=<SHA-256 of MeerRadio.3dsx>
 * and update.sig, its signature. */
typedef struct {
    int build;
    char tag[32];
    char cia[65], tdsx[65];
} Manifest;

/* false unless every field is there and well formed */
bool manifest_parse(const char *text, Manifest *m);

/* true when sig (DER ECDSA, as `openssl dgst -sha256 -sign` writes it) signs data[0..n)
 * for the DER public key `key` */
bool manifest_signed(const unsigned char *key, size_t keylen, const void *data, size_t n,
                     const unsigned char *sig, size_t siglen);

/* lowercase hex of a SHA-256 digest */
void sha256_hex(const unsigned char d[32], char out[65]);
