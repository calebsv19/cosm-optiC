#pragma once

#include "app/ray_tracing_sha256.h"
#include <stdio.h>
#include <string.h>

#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#endif

/* The cache reads large payloads even on hits. Accelerate SHA-256 on macOS
 * without changing the bytes or requiring a new dependency on other hosts. */
static inline bool runtime_mesh_cache_hash(FILE *file, long left, char digest[65]) {
    unsigned char buffer[32768];
#ifdef __APPLE__
    CC_SHA256_CTX hash;
    if (CC_SHA256_Init(&hash) != 1) return false;
#else
    RayTracingSha256Context hash;
    ray_tracing_sha256_init(&hash);
#endif
    while (left > 0) {
        size_t count = left > (long)sizeof(buffer) ? sizeof(buffer) : (size_t)left;
        if (fread(buffer, 1, count, file) != count) return false;
#ifdef __APPLE__
        if (CC_SHA256_Update(&hash, buffer, (CC_LONG)count) != 1) return false;
#else
        ray_tracing_sha256_update(&hash, buffer, count);
#endif
        left -= (long)count;
    }
#ifdef __APPLE__
    unsigned char bytes[CC_SHA256_DIGEST_LENGTH];
    if (CC_SHA256_Final(bytes, &hash) != 1) return false;
    for (size_t i = 0; i < sizeof(bytes); ++i)
        snprintf(digest + i*2, 3, "%02x", (unsigned)bytes[i]);
#else
    ray_tracing_sha256_finish_hex(&hash, digest);
#endif
    return true;
}

static inline bool runtime_mesh_cache_file_digest(const char *path, char digest[65]) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    bool ok = size >= 0 && fseek(f, 0, SEEK_SET) == 0 && runtime_mesh_cache_hash(f, size, digest);
    return fclose(f) == 0 && ok;
}

/* Private cache records carry a SHA-256 trailer. Verify on the same open
 * descriptor before decoding counts or publishing any geometry. */
static inline bool runtime_mesh_cache_seal(FILE *file, bool writing) {
    enum { trailer = RAY_TRACING_SHA256_HEX_SIZE - 1 };
    char stored[trailer], digest[RAY_TRACING_SHA256_HEX_SIZE];
    if (fseek(file, 0, SEEK_END) != 0) return false;
    long size = ftell(file);
    if (size <= trailer || fseek(file, 0, SEEK_SET) != 0 ||
        !runtime_mesh_cache_hash(file, writing ? size : size - trailer, digest)) return false;
    if (writing) {
        return fseek(file, 0, SEEK_CUR) == 0 && fwrite(digest, 1, trailer, file) == trailer;
    }
    return fread(stored, 1, trailer, file) == trailer &&
           memcmp(stored, digest, trailer) == 0 && fseek(file, 0, SEEK_SET) == 0;
}
