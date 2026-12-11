/*
 * Host-side check for source/manifest.c: the signed update.txt the app trusts before it
 * installs anything. The signature below was made with `openssl dgst -sha256 -sign` and
 * the real private key, so this also proves update_key.h is that key's public half.
 * Needs the mbedTLS 2.28 headers (Debian bookworm: libmbedtls-dev), like the 3DS build:
 *
 *   gcc -Isource test/manifest_test.c source/manifest.c -lmbedcrypto -o manifest_test && ./manifest_test
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "manifest.h"
#include "update_key.h"

static const char sample[] =
    "build=7\n"
    "tag=v1.0.7\n"
    "cia=ca978112ca1bbdcafac231b39a23dc4da786eff8147c4e72b9807785afee48bb\n"
    "3dsx=3e23e8160039594a33894f6564e1b1348bbd7a0088d42c4acb73eeaed59c009d\n";

static const unsigned char sample_sig[] = {
  0x30, 0x45, 0x02, 0x20, 0x14, 0xfc, 0xc9, 0x09, 0x3a, 0x8a, 0x53, 0xe5,
  0x31, 0x2c, 0xd0, 0xc4, 0xba, 0x0b, 0x76, 0x33, 0xfa, 0x4f, 0x8d, 0x68,
  0x2a, 0x84, 0xf1, 0xb3, 0xa2, 0xa3, 0x48, 0x95, 0x26, 0xec, 0x8a, 0x0b,
  0x02, 0x21, 0x00, 0xd7, 0xab, 0x99, 0x86, 0x19, 0x42, 0x55, 0xaa, 0x08,
  0xb3, 0xdd, 0xf8, 0x42, 0xb1, 0x1d, 0xcf, 0xe2, 0x1d, 0x32, 0x9a, 0x2e,
  0x92, 0x10, 0x08, 0x50, 0x8a, 0x00, 0x09, 0x23, 0x91, 0x38, 0x8f
};

static bool signed_ok(const char *text, const unsigned char *sig, size_t n) {
    return manifest_signed(update_key, sizeof update_key, text, strlen(text), sig, n);
}

static bool parses(const char *text) {
    Manifest m;
    return manifest_parse(text, &m);
}

int main(void) {
    /* the signature: right text, then one changed byte anywhere */
    assert(signed_ok(sample, sample_sig, sizeof sample_sig));
    char t[sizeof sample];
    memcpy(t, sample, sizeof sample);
    t[6] = '8';                                              /* build=8: a newer number, not signed */
    assert(!signed_ok(t, sample_sig, sizeof sample_sig));
    unsigned char s[sizeof sample_sig];
    for (size_t i = 0; i < sizeof s; i++) {
        memcpy(s, sample_sig, sizeof s);
        s[i] ^= 1;
        assert(!signed_ok(sample, s, sizeof s));
    }
    assert(!signed_ok(sample, sample_sig, sizeof sample_sig - 1));
    assert(!signed_ok(sample, (const unsigned char *)"", 0));
    assert(!manifest_signed((const unsigned char *)"junk", 4, sample, strlen(sample), sample_sig, sizeof sample_sig));

    /* the fields */
    Manifest m;
    assert(manifest_parse(sample, &m) && m.build == 7 && !strcmp(m.tag, "v1.0.7"));
    assert(!strcmp(m.cia, "ca978112ca1bbdcafac231b39a23dc4da786eff8147c4e72b9807785afee48bb"));
    assert(!strcmp(m.tdsx, "3e23e8160039594a33894f6564e1b1348bbd7a0088d42c4acb73eeaed59c009d"));
    const char *h = "cia=ca978112ca1bbdcafac231b39a23dc4da786eff8147c4e72b9807785afee48bb\r\n"
                    "3dsx=3e23e8160039594a33894f6564e1b1348bbd7a0088d42c4acb73eeaed59c009d";
    char x[512];
    snprintf(x, sizeof x, "tag=v2\r\nbuild=12\r\n%s", h);                 /* any order, CRLF, no last newline */
    assert(manifest_parse(x, &m) && m.build == 12 && !strcmp(m.tag, "v2"));
    snprintf(x, sizeof x, "build=12\n%s", h);           assert(!parses(x));   /* no tag */
    snprintf(x, sizeof x, "tag=v2\n%s", h);             assert(!parses(x));   /* no build */
    snprintf(x, sizeof x, "build=0\ntag=v2\n%s", h);    assert(!parses(x));
    snprintf(x, sizeof x, "build=12x\ntag=v2\n%s", h);  assert(!parses(x));
    snprintf(x, sizeof x, "build=\ntag=v2\n%s", h);     assert(!parses(x));
    snprintf(x, sizeof x, "build=12\ntag=../../x\n%s", h); assert(!parses(x)); /* goes into the download URL */
    snprintf(x, sizeof x, "build=12\ntag=v2?a=b\n%s", h);  assert(!parses(x));
    assert(!parses("build=12\ntag=v2\ncia=abc\n3dsx=def\n"));
    snprintf(x, sizeof x, "build=12\ntag=v2\ncia=%064d\n3dsx=zz%062d\n", 0, 0); assert(!parses(x));
    assert(!parses(""));

    char hex[65];
    unsigned char d[32];
    for (int i = 0; i < 32; i++) d[i] = (unsigned char)(i * 9);
    sha256_hex(d, hex);
    assert(strlen(hex) == 64 && !strncmp(hex, "0009121b", 8) && !strcmp(hex + 60, "0e17"));

    puts("ok");
    return 0;
}
