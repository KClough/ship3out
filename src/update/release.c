#define _GNU_SOURCE
#include <SDL3/SDL.h>
#include "transport.h"
#include "release-public.h"
#include <openssl/pem.h>
#include <openssl/evp.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAG_PATH UPDATE_REPO "/releases/tag/v"
#define MAX_DOWNLOAD (256u << 20)
#if defined(__aarch64__) || defined(_M_ARM64)
#define CPU "aarch64"
#else
#define CPU "x86_64"
#endif
#if defined(__ANDROID__)
#define SUFFIX "android-arm64.apk"
#elif defined(_WIN32)
#define SUFFIX "windows-" CPU ".zip"
#elif defined(__APPLE__) && defined(__aarch64__)
#define SUFFIX "macos-arm64.app.zip"
#elif defined(__APPLE__)
#define SUFFIX "macos-amd64.app.zip"
#else
#define SUFFIX "linux-" CPU "-appimage.zip"
#endif

enum { SIGNATURE_BYTES = 29792, DIGEST_BYTES = 64 };
/* Accessed by one update worker at a time. Publish only after verification. */
static int offered;
static unsigned char expected[DIGEST_BYTES];

typedef struct {
    unsigned char *bytes;
    size_t size, limit;
    SDL_IOStream *out;
    EVP_MD_CTX *hash;
} Response;

static bool receive(void *context, const void *data, size_t n)
{
    Response *r = context;
    if (n > r->limit - r->size) return false;
    if (r->out) {
        if (SDL_WriteIO(r->out, data, n) != n || EVP_DigestUpdate(r->hash, data, n) != 1) return false;
    } else memcpy(r->bytes + r->size, data, n);
    r->size += n;
    return true;
}

static bool fetch(int version, const char *name, Response *r)
{
    char path[256];
    SDL_snprintf(path, sizeof path, UPDATE_REPO "/releases/download/v%d/%s", version, name);
    return ship_update_http(path, receive, r, NULL);
}

static int tag_version(const char *url)
{
    if (!strncmp(url, UPDATE_ORIGIN, sizeof UPDATE_ORIGIN - 1)) url += sizeof UPDATE_ORIGIN - 1;
    if (strncmp(url, TAG_PATH, sizeof TAG_PATH - 1)) return -1;
    const char *s = url + sizeof TAG_PATH - 1;
    if (*s < '1' || *s > '9') return -1;
    int n = 0;
    for (; *s; s++) {
        int d = *s - '0';
        if (d < 0 || d > 9 || n > (INT_MAX - d) / 10) return -1;
        n = n * 10 + d;
    }
    return n;
}

static bool signed_checksum(const unsigned char *pem, int pem_size, const Response *manifest, const Response *sig,
                            const char *name, unsigned char digest[DIGEST_BYTES])
{
    BIO *bio = BIO_new_mem_buf(pem, pem_size);
    EVP_PKEY *p = bio ? PEM_read_bio_PUBKEY(bio, NULL, NULL, NULL) : NULL;
    BIO_free(bio);
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    bool ok = p && ctx && sig->size == SIGNATURE_BYTES && EVP_PKEY_is_a(p, "SLH-DSA-SHA2-256s") &&
        EVP_DigestVerifyInit(ctx, NULL, NULL, NULL, p) == 1 &&
        EVP_DigestVerify(ctx, sig->bytes, sig->size, manifest->bytes, manifest->size) == 1;
    EVP_MD_CTX_free(ctx);
    EVP_PKEY_free(p);
    if (!ok) return false;
    const unsigned char *end = manifest->bytes + manifest->size;
    size_t len = strlen(name);
    bool found = false;
    for (const unsigned char *line = manifest->bytes; line < end;) {
        const unsigned char *nl = memchr(line, '\n', (size_t)(end - line));
        const unsigned char *eol = nl ? nl : end;
        const size_t hex = 2 * DIGEST_BYTES;
        if ((size_t)(eol - line) == hex + 2 + len && line[hex] == ' ' && (line[hex+1] == ' ' || line[hex+1] == '*') &&
            !memcmp(line + hex + 2, name, len)) {
            if (found) return false;
            for (size_t i = 0; i < hex; i++) {
                int c = SDL_tolower(line[i]);
                int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
                if (d < 0) return false;
                if (i & 1) digest[i/2] |= d; else digest[i/2] = (unsigned char)(d << 4);
            }
            found = true;
        }
        line = nl ? nl + 1 : end;
    }
    return found;
}

static int check_release(int current, const unsigned char *key, int key_size)
{
    offered = 0;
    /* Forgejo's latest stable release redirects to its canonical tag. No JSON,
     * release-page download or untrusted asset URL is needed. */
    char redirect[UPDATE_LOCATION];
    int n = ship_update_http(UPDATE_REPO "/releases/latest", NULL, NULL, redirect) ? tag_version(redirect) : -1;
    if (n > current) {
        unsigned char manifest_data[65536], signature[SIGNATURE_BYTES];
        Response m = {.bytes=manifest_data, .limit=sizeof manifest_data}, s = {.bytes=signature, .limit=sizeof signature};
        char name[80];
        SDL_snprintf(name, sizeof name, "ship3out-v%d-" SUFFIX, n);
        if (fetch(n, "SHA512SUMS", &m) && fetch(n, "SHA512SUMS.sig", &s) &&
            signed_checksum(key, key_size, &m, &s, name, expected)) offered = n;
        else n = -1;
    } else if (n > 0) n = 0;
    return n;
}

int ship_update_check(int current)
{
    return check_release(current, ship_public_key, sizeof ship_public_key);
}

static bool download(const char *name, const char *path)
{
    Response r = {.limit=MAX_DOWNLOAD, .out=SDL_IOFromFile(path, "wb"), .hash=EVP_MD_CTX_new()};
    unsigned char sum[DIGEST_BYTES];
    bool ok = r.out && r.hash && EVP_DigestInit_ex(r.hash, EVP_sha512(), NULL) == 1 &&
        fetch(offered, name, &r) && EVP_DigestFinal_ex(r.hash, sum, NULL) == 1 && !memcmp(expected, sum, sizeof sum);
    if (r.out && !SDL_CloseIO(r.out)) ok = false;
    EVP_MD_CTX_free(r.hash);
    return ok;
}

#include "install.h"
