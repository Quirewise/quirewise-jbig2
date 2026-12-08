/*
 * Robustness smoke test: truncated and mutated streams must never crash and
 * must never write past the caller's buffer.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "quirewise/jbig2/jbig2.h"

static int failures = 0;

#define CHECK(cond, message)                                                 \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL: %s (%s:%d)\n", message, __FILE__,        \
                    __LINE__);                                               \
            failures++;                                                      \
        }                                                                    \
    } while (0)

#define CANARY_SIZE 64u

static unsigned char *slurp(const char *path, size_t *out_size) {
    FILE *file = fopen(path, "rb");
    unsigned char *data;
    long length;
    if (file == NULL) {
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    length = ftell(file);
    if (length <= 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    data = (unsigned char *)malloc((size_t)length);
    if (data != NULL && fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        data = NULL;
    }
    fclose(file);
    if (data != NULL) {
        *out_size = (size_t)length;
    }
    return data;
}

static uint32_t rng_state = 0x9E3779B9u;

static uint32_t rng_next(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

/* Decodes into a buffer wrapped in canaries and verifies they survive. */
static void decode_guarded(const unsigned char *data, size_t size) {
    uint32_t width = 0;
    uint32_t height = 0;
    size_t stride;
    size_t raster;
    unsigned char *buffer;
    size_t i;
    int canary_ok = 1;

    if (qwjbig2_probe(data, size, &width, &height) != QW_STATUS_OK) {
        return;
    }
    if (width == 0u || height == 0u || width > 100000u || height > 100000u) {
        return;
    }
    stride = qwjbig2_row_bytes(width);
    if (stride == 0u || stride > SIZE_MAX / (size_t)height) {
        return;
    }
    raster = stride * (size_t)height;
    if (raster > 64u * 1024u * 1024u) {
        return;
    }
    buffer = (unsigned char *)malloc(raster + 2u * CANARY_SIZE);
    if (buffer == NULL) {
        return;
    }
    memset(buffer, 0xA5, CANARY_SIZE);
    memset(buffer + CANARY_SIZE, 0x00, raster);
    memset(buffer + CANARY_SIZE + raster, 0x5A, CANARY_SIZE);
    (void)qwjbig2_decode(data, size, width, height, buffer + CANARY_SIZE,
                         raster, NULL, NULL);
    for (i = 0; i < CANARY_SIZE; i++) {
        if (buffer[i] != 0xA5 ||
            buffer[CANARY_SIZE + raster + i] != 0x5A) {
            canary_ok = 0;
            break;
        }
    }
    CHECK(canary_ok, "decode wrote outside the output buffer");
    free(buffer);
}

int main(int argc, char **argv) {
    const char *directory;
    const char *names[] = {"bench-baseline.jb2", "bench-symhuff-runcodes.jb2",
                           "bench-text-composite.jb2", "symbol-dict.jb2",
                           "file-header.jb2"};
    size_t n;
    char path[1024];
    uint32_t rounds = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 10) : 64u;

    directory = getenv("QW_JBIG2_DATA_DIR");
    if (directory == NULL || directory[0] == '\0') {
        directory = "tests/data/jbig2";
    }
    CHECK(qwjbig2_abi_version() == QUIREWISE_JBIG2_ABI_VERSION, "abi version");
    for (n = 0; n < sizeof(names) / sizeof(names[0]); n++) {
        size_t size = 0;
        unsigned char *data;
        size_t truncation;
        uint32_t round;
        snprintf(path, sizeof(path), "%s/%s", directory, names[n]);
        data = slurp(path, &size);
        CHECK(data != NULL, "fixture readable");
        if (data == NULL) {
            continue;
        }
        /* Every truncation point must be rejected or survive safely. */
        for (truncation = 1; truncation < size; truncation++) {
            decode_guarded(data, truncation);
        }
        /* Random single-byte mutations. */
        for (round = 0; round < rounds; round++) {
            size_t index = (size_t)(rng_next() % (uint32_t)size);
            unsigned char saved = data[index];
            data[index] = (unsigned char)(saved ^ (unsigned char)(rng_next() | 1u));
            decode_guarded(data, size);
            data[index] = saved;
        }
        free(data);
    }
    if (failures != 0) {
        fprintf(stderr, "%d jbig2 robustness check(s) failed\n", failures);
        return 1;
    }
    printf("jbig2 robustness checks passed\n");
    return 0;
}
