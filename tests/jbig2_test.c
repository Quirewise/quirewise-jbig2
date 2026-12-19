#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "quirewise/jbig2/jbig2.h"
#include "internal/mmr.h"

/* Fixture directory, supplied by CTest (see CMakeLists.txt). */
static const char *data_dir(void) {
    const char *env = getenv("QW_JBIG2_DATA_DIR");
    return env != NULL && env[0] != '\0' ? env : "tests/data/jbig2";
}

static void fixture_path(char *out, size_t capacity, const char *name) {
    snprintf(out, capacity, "%s/%s", data_dir(), name);
}

static int failures = 0;

#define CHECK(cond, message)                                              \
    do {                                                                  \
        if (!(cond)) {                                                    \
            fprintf(stderr, "FAIL: %s (%s:%d)\n", message, __FILE__,       \
                    __LINE__);                                            \
            failures++;                                                   \
        }                                                                 \
    } while (0)

static uint32_t rng_state = 0x12345678u;

static uint32_t rng_next(void) {
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state;
}

static void paint_pattern(uint8_t *bits, uint32_t width, uint32_t height,
                          int pattern) {
    size_t stride = ((size_t)width + 7u) / 8u;
    uint32_t x;
    uint32_t y;
    memset(bits, 0, stride * height);
    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            int ink = 0;
            switch (pattern) {
            case 0:
                ink = ((x / 3u) + (y / 2u)) % 2u == 0u;
                break;
            case 1:
                ink = x % 8u == 0u || y % 5u == 0u;
                break;
            case 2:
                ink = (x * 7u + y * 3u) % 11u < 3u;
                break;
            case 3:
                ink = x >= width / 4u && x < width * 3u / 4u &&
                      y >= height / 4u && y < height * 3u / 4u;
                break;
            case 4:
                ink = (rng_next() >> 15) & 1u;
                break;
            case 5:
                ink = (x + y) % 2u == 0u;
                break;
            default:
                ink = 0;
                break;
            }
            if (ink) {
                bits[(size_t)y * stride + (size_t)x / 8u] |=
                    (uint8_t)(0x80u >> (x & 7u));
            }
        }
    }
}

static void roundtrip(const char *label, uint32_t width, uint32_t height,
                      int pattern) {
    size_t stride = ((size_t)width + 7u) / 8u;
    size_t inner = stride * height;
    size_t bound = qwjbig2_encode_bound(width, height);
    uint8_t *bits = (uint8_t *)malloc(inner);
    uint8_t *encoded = (uint8_t *)malloc(bound);
    uint8_t *encoded2 = (uint8_t *)malloc(bound);
    uint8_t *decoded = (uint8_t *)malloc(inner);
    size_t encoded_size = 0u;
    size_t encoded2_size = 0u;
    uint32_t out_width = 0u;
    uint32_t out_height = 0u;
    char message[160];
    CHECK(bits != NULL && encoded != NULL && encoded2 != NULL &&
              decoded != NULL,
          "allocation");
    if (bits == NULL || encoded == NULL || encoded2 == NULL ||
        decoded == NULL) {
        free(bits);
        free(encoded);
        free(encoded2);
        free(decoded);
        return;
    }
    paint_pattern(bits, width, height, pattern);
    snprintf(message, sizeof(message), "%s encode", label);
    CHECK(qwjbig2_encode(bits, inner, width, height, encoded, bound,
                              &encoded_size) == QW_STATUS_OK,
          message);
    snprintf(message, sizeof(message), "%s deterministic", label);
    CHECK(qwjbig2_encode(bits, inner, width, height, encoded2, bound,
                              &encoded2_size) == QW_STATUS_OK,
          message);
    CHECK(encoded_size == encoded2_size &&
              memcmp(encoded, encoded2, encoded_size) == 0,
          message);
    snprintf(message, sizeof(message), "%s size sane", label);
    CHECK(encoded_size > 0u && encoded_size < bound, message);
    memset(decoded, 0xAA, inner);
    snprintf(message, sizeof(message), "%s decode", label);
    CHECK(qwjbig2_decode(encoded, encoded_size, width, height, decoded,
                              inner, &out_width, &out_height) == QW_STATUS_OK,
          message);
    CHECK(out_width == width && out_height == height, "decoded dimensions");
    snprintf(message, sizeof(message), "%s pixel exact", label);
    CHECK(memcmp(decoded, bits, inner) == 0, message);
    free(bits);
    free(encoded);
    free(encoded2);
    free(decoded);
}

static void test_roundtrips(void) {
    static const uint32_t widths[] = {1u,  7u,  8u,  9u,  16u, 31u,
                                      63u, 64u, 65u, 127u, 128u, 320u};
    static const uint32_t heights[] = {1u, 2u, 5u, 17u, 40u};
    size_t w;
    size_t h;
    for (w = 0; w < sizeof(widths) / sizeof(widths[0]); w++) {
        for (h = 0; h < sizeof(heights) / sizeof(heights[0]); h++) {
            char label[64];
            snprintf(label, sizeof(label), "generic %ux%u", widths[w],
                     heights[h]);
            roundtrip(label, widths[w], heights[h], (int)(w * 5u + h) % 6);
        }
    }
}

static void test_unsupported(void) {
    uint8_t bits[16];
    uint8_t encoded[4096];
    uint8_t decoded[16];
    size_t encoded_size = 0u;
    uint32_t width = 8u;
    uint32_t height = 2u;
    memset(bits, 0, sizeof(bits));
    bits[0] = 0xFFu;
    CHECK(qwjbig2_encode(bits, sizeof(bits), width, height, encoded,
                              sizeof(encoded), &encoded_size) == QW_STATUS_OK,
          "unsupported fixture encodes");
    /* Truncated stream. */
    CHECK(qwjbig2_decode(encoded, 4u, width, height, decoded,
                               sizeof(decoded), NULL, NULL) != QW_STATUS_OK,
          "truncated stream rejected");
    /* Wrong dimensions. */
    CHECK(qwjbig2_decode(encoded, encoded_size, width + 1u, height,
                               decoded, sizeof(decoded), NULL, NULL) != QW_STATUS_OK,
          "dimension mismatch rejected");
    /* Tiny output buffer. */
    CHECK(qwjbig2_decode(encoded, encoded_size, width, height, decoded,
                               1u, NULL, NULL) != QW_STATUS_OK,
          "small output rejected");
    /* Random bytes are not a valid stream. */
    memset(encoded, 0x5A, sizeof(encoded));
    CHECK(qwjbig2_decode(encoded, sizeof(encoded), width, height,
                               decoded, sizeof(decoded), NULL, NULL) != QW_STATUS_OK,
          "garbage rejected");
}

/* Builds a page-info + immediate generic region (MMR) stream by hand. */
static size_t build_mmr_stream(uint8_t *out, size_t capacity,
                               const uint8_t *bits, size_t stride,
                               uint32_t width, uint32_t height) {
    size_t mq_bound = qwjbig2_mmr_g4_bound(width, height);
    uint8_t *g4 = (uint8_t *)malloc(mq_bound);
    size_t g4_size = 0u;
    size_t pos = 0u;
    size_t data_size;
    size_t i;
    if (g4 == NULL) {
        return 0u;
    }
    if (!qwjbig2_mmr_g4_encode(bits, stride * height, width, height, g4,
                               mq_bound, &g4_size)) {
        free(g4);
        return 0u;
    }
    /* Page info: number 0, type 48, page 1, 19 data bytes. */
    {
        uint8_t header[11] = {0, 0, 0, 0, 48, 0, 1, 0, 0, 0, 19};
        uint8_t info[19];
        memset(info, 0, sizeof(info));
        info[0] = (uint8_t)(width >> 24);
        info[1] = (uint8_t)(width >> 16);
        info[2] = (uint8_t)(width >> 8);
        info[3] = (uint8_t)width;
        info[4] = (uint8_t)(height >> 24);
        info[5] = (uint8_t)(height >> 16);
        info[6] = (uint8_t)(height >> 8);
        info[7] = (uint8_t)height;
        info[16] = 0x01u;
        if (pos + sizeof(header) + sizeof(info) > capacity) {
            free(g4);
            return 0u;
        }
        memcpy(out + pos, header, sizeof(header));
        pos += sizeof(header);
        memcpy(out + pos, info, sizeof(info));
        pos += sizeof(info);
    }
    /* Generic region: number 1, type 38, page 1. */
    data_size = 17u + 1u + g4_size;
    {
        uint8_t header[12];
        header[0] = 0u;
        header[1] = 0u;
        header[2] = 0u;
        header[3] = 1u;
        header[4] = 38u;
        header[5] = 0u;
        header[6] = 1u;
        header[7] = (uint8_t)(data_size >> 24);
        header[8] = (uint8_t)(data_size >> 16);
        header[9] = (uint8_t)(data_size >> 8);
        header[10] = (uint8_t)data_size;
        header[11] = 0u;
        if (pos + 11u + 17u + 1u + g4_size > capacity) {
            free(g4);
            return 0u;
        }
        memcpy(out + pos, header, 11u);
        pos += 11u;
    }
    {
        uint8_t region[18];
        memset(region, 0, sizeof(region));
        region[0] = (uint8_t)(width >> 24);
        region[1] = (uint8_t)(width >> 16);
        region[2] = (uint8_t)(width >> 8);
        region[3] = (uint8_t)width;
        region[4] = (uint8_t)(height >> 24);
        region[5] = (uint8_t)(height >> 16);
        region[6] = (uint8_t)(height >> 8);
        region[7] = (uint8_t)height;
        region[17] = 1u; /* MMR */
        memcpy(out + pos, region, sizeof(region));
        pos += sizeof(region);
    }
    memcpy(out + pos, g4, g4_size);
    pos += g4_size;
    /* End of page + end of file. */
    {
        uint8_t eop[11] = {0, 0, 0, 2, 49, 0, 1, 0, 0, 0, 0};
        uint8_t eof[11] = {0, 0, 0, 3, 51, 0, 0, 0, 0, 0, 0};
        if (pos + sizeof(eop) + sizeof(eof) > capacity) {
            free(g4);
            return 0u;
        }
        memcpy(out + pos, eop, sizeof(eop));
        pos += sizeof(eop);
        memcpy(out + pos, eof, sizeof(eof));
        pos += sizeof(eof);
    }
    free(g4);
    (void)i;
    return pos;
}

static void test_mmr_stream(void) {
    uint32_t width = 61u;
    uint32_t height = 23u;
    size_t stride = ((size_t)width + 7u) / 8u;
    size_t inner = stride * height;
    uint8_t bits[256];
    uint8_t encoded[8192];
    uint8_t decoded[256];
    size_t encoded_size;
    memset(bits, 0, sizeof(bits));
    paint_pattern(bits, width, height, 2);
    encoded_size = build_mmr_stream(encoded, sizeof(encoded), bits, stride,
                                    width, height);
    CHECK(encoded_size > 0u, "mmr stream built");
    CHECK(qwjbig2_decode(encoded, encoded_size, width, height, decoded,
                              inner, NULL, NULL) == QW_STATUS_OK,
          "mmr stream decodes");
    CHECK(memcmp(decoded, bits, inner) == 0, "mmr stream pixel exact");
}

/* Builds a page-info plus one immediate generic region (MMR) where the
 * region may be larger than the fixed page, matching streams whose
 * unknown-length upper bound exceeds the page height. */
static size_t build_mmr_region_stream(uint8_t *out, size_t capacity,
                                      const uint8_t *bits, size_t stride,
                                      uint32_t page_width, uint32_t page_height,
                                      uint32_t rw, uint32_t rh,
                                      uint32_t rx, uint32_t ry) {
    size_t mq_bound = qwjbig2_mmr_g4_bound(rw, rh);
    uint8_t *g4 = (uint8_t *)malloc(mq_bound);
    size_t g4_size = 0u;
    size_t pos = 0u;
    size_t data_size;
    if (g4 == NULL) {
        return 0u;
    }
    if (!qwjbig2_mmr_g4_encode(bits, stride * rh, rw, rh, g4, mq_bound,
                               &g4_size)) {
        free(g4);
        return 0u;
    }
    {
        uint8_t header[11] = {0, 0, 0, 0, 48, 0, 1, 0, 0, 0, 19};
        uint8_t info[19];
        memset(info, 0, sizeof(info));
        info[0] = (uint8_t)(page_width >> 24);
        info[1] = (uint8_t)(page_width >> 16);
        info[2] = (uint8_t)(page_width >> 8);
        info[3] = (uint8_t)page_width;
        info[4] = (uint8_t)(page_height >> 24);
        info[5] = (uint8_t)(page_height >> 16);
        info[6] = (uint8_t)(page_height >> 8);
        info[7] = (uint8_t)page_height;
        info[16] = 0x01u;
        if (pos + sizeof(header) + sizeof(info) > capacity) {
            free(g4);
            return 0u;
        }
        memcpy(out + pos, header, sizeof(header));
        pos += sizeof(header);
        memcpy(out + pos, info, sizeof(info));
        pos += sizeof(info);
    }
    data_size = 18u + g4_size;
    {
        uint8_t header[12];
        header[0] = 0u;
        header[1] = 0u;
        header[2] = 0u;
        header[3] = 1u;
        header[4] = 38u;
        header[5] = 0u;
        header[6] = 1u;
        header[7] = (uint8_t)(data_size >> 24);
        header[8] = (uint8_t)(data_size >> 16);
        header[9] = (uint8_t)(data_size >> 8);
        header[10] = (uint8_t)data_size;
        header[11] = 0u;
        if (pos + 11u + 18u + g4_size > capacity) {
            free(g4);
            return 0u;
        }
        memcpy(out + pos, header, 11u);
        pos += 11u;
    }
    {
        uint8_t region[18];
        memset(region, 0, sizeof(region));
        region[0] = (uint8_t)(rw >> 24);
        region[1] = (uint8_t)(rw >> 16);
        region[2] = (uint8_t)(rw >> 8);
        region[3] = (uint8_t)rw;
        region[4] = (uint8_t)(rh >> 24);
        region[5] = (uint8_t)(rh >> 16);
        region[6] = (uint8_t)(rh >> 8);
        region[7] = (uint8_t)rh;
        region[8] = (uint8_t)(rx >> 24);
        region[9] = (uint8_t)(rx >> 16);
        region[10] = (uint8_t)(rx >> 8);
        region[11] = (uint8_t)rx;
        region[12] = (uint8_t)(ry >> 24);
        region[13] = (uint8_t)(ry >> 16);
        region[14] = (uint8_t)(ry >> 8);
        region[15] = (uint8_t)ry;
        region[17] = 1u; /* MMR */
        memcpy(out + pos, region, sizeof(region));
        pos += sizeof(region);
    }
    memcpy(out + pos, g4, g4_size);
    pos += g4_size;
    {
        uint8_t eop[11] = {0, 0, 0, 2, 49, 0, 1, 0, 0, 0, 0};
        uint8_t eof[11] = {0, 0, 0, 3, 51, 0, 0, 0, 0, 0, 0};
        if (pos + sizeof(eop) + sizeof(eof) > capacity) {
            free(g4);
            return 0u;
        }
        memcpy(out + pos, eop, sizeof(eop));
        pos += sizeof(eop);
        memcpy(out + pos, eof, sizeof(eof));
        pos += sizeof(eof);
    }
    free(g4);
    return pos;
}

/* A 450-row generic region placed on a 400-row page must be composited
 * only for the visible rows instead of writing past the page bitmap. */
static void test_generic_region_clipped(void) {
    uint32_t width = 61u;
    uint32_t page_height = 400u;
    uint32_t region_height = 450u;
    size_t stride = ((size_t)width + 7u) / 8u;
    size_t region_inner = stride * region_height;
    size_t page_inner = stride * page_height;
    uint8_t *bits;
    uint8_t *encoded;
    uint8_t *decoded;
    size_t encoded_size;
    size_t bound = 65536u;
    memset(&bits, 0, sizeof(bits));
    bits = (uint8_t *)malloc(region_inner);
    encoded = (uint8_t *)malloc(bound);
    decoded = (uint8_t *)malloc(page_inner + 64u);
    CHECK(bits != NULL && encoded != NULL && decoded != NULL,
          "clipped-region buffers");
    if (bits == NULL || encoded == NULL || decoded == NULL) {
        free(bits);
        free(encoded);
        free(decoded);
        return;
    }
    paint_pattern(bits, width, region_height, 1);
    encoded_size = build_mmr_region_stream(encoded, bound, bits, stride,
                                           width, page_height, width,
                                           region_height, 0u, 0u);
    CHECK(encoded_size > 0u, "clipped-region stream built");
    memset(decoded, 0xA5, page_inner + 64u);
    CHECK(qwjbig2_decode(encoded, encoded_size, width, page_height, decoded,
                         page_inner + 64u, NULL, NULL) == QW_STATUS_OK,
          "clipped-region stream decodes");
    CHECK(memcmp(decoded, bits, page_inner) == 0,
          "only page rows are composited");
    {
        size_t i;
        int guard = 1;
        for (i = 0u; i < 64u; ++i) {
            if (decoded[page_inner + i] != 0xA5u) guard = 0;
        }
        CHECK(guard, "decode stops at the output capacity");
    }
    free(bits);
    free(encoded);
    free(decoded);
}

static unsigned char *read_file(const char *path, size_t *size) {
    FILE *file = fopen(path, "rb");
    unsigned char *data;
    long length;
    if (file == NULL) {
        return NULL;
    }
    fseek(file, 0, SEEK_END);
    length = ftell(file);
    fseek(file, 0, SEEK_SET);
    if (length <= 0) {
        fclose(file);
        return NULL;
    }
    data = (unsigned char *)malloc((size_t)length);
    if (data == NULL || fread(data, 1, (size_t)length, file) !=
                             (size_t)length) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    *size = (size_t)length;
    return data;
}

static int pbm_raster(const unsigned char *pbm, size_t pbm_size,
                      unsigned *width, unsigned *height,
                      const unsigned char **raster, size_t *raster_size) {
    size_t pos = 0;
    char magic[3];
    size_t skip;
    if (pbm_size < 3u || pbm[0] != 'P' || pbm[1] != '4') {
        return 0;
    }
    while (pos < pbm_size && pbm[pos] != '\n') {
        pos++;
    }
    if (pos >= pbm_size) {
        return 0;
    }
    pos++;
    if (sscanf((const char *)pbm + 2u, "%u %u", width, height) != 2) {
        return 0;
    }
    skip = pos;
    /* Header is "P4\n<w> <h>\n": find the second newline after the magic. */
    {
        int newlines = 0;
        size_t cursor = 0u;
        while (cursor < pbm_size && newlines < 2) {
            if (pbm[cursor] == '\n') {
                newlines++;
            }
            cursor++;
        }
        if (newlines < 2) {
            return 0;
        }
        skip = cursor;
    }
    (void)magic;
    *raster = pbm + skip;
    *raster_size = pbm_size - skip;
    return 1;
}

static void test_fixture(const char *jb2_path, const char *pbm_path) {
    size_t jb2_size = 0u;
    size_t pbm_size = 0u;
    unsigned char *jb2 = read_file(jb2_path, &jb2_size);
    unsigned char *pbm = read_file(pbm_path, &pbm_size);
    unsigned width = 0u;
    unsigned height = 0u;
    const unsigned char *raster = NULL;
    size_t raster_size = 0u;
    size_t stride;
    unsigned char *decoded;
    if (jb2 != NULL && pbm != NULL &&
        pbm_raster(pbm, pbm_size, &width, &height, &raster, &raster_size)) {
        stride = ((size_t)width + 7u) / 8u;
        decoded = (unsigned char *)malloc(stride * height);
        if (decoded != NULL) {
            CHECK(qwjbig2_decode(jb2, jb2_size, width, height, decoded,
                                      stride * height, NULL, NULL) == QW_STATUS_OK,
                  "fixture decodes");
            CHECK(raster_size >= stride * height &&
                      memcmp(decoded, raster, stride * height) == 0,
                  "fixture pixels match");
            free(decoded);
        } else {
            CHECK(0, "fixture buffer");
        }
    } else {
        CHECK(0, "fixture files readable");
    }
    free(jb2);
    free(pbm);
}

static uint64_t fnv1a64(const unsigned char *data, size_t size) {
    uint64_t value = UINT64_C(0xCBF29CE484222325);
    size_t i;
    for (i = 0; i < size; i++) {
        value ^= data[i];
        value *= UINT64_C(0x100000001B3);
    }
    return value;
}

#define QW_JBIG2_BENCH_WIDTH 399u
#define QW_JBIG2_BENCH_HEIGHT 400u
#define QW_JBIG2_BENCH_HASH UINT64_C(0xa559fc277eb2f538)

/* The jbig2-bench fixtures all encode the same 399x400 test bitmap with
 * different feature sets (templates 0-3, custom AT, TPGDON, striping,
 * symbol imports/context reuse, empty dictionaries, text reference corners,
 * unknown segment length). The expected output is the common bitmap. */
static void test_bench_fixture(const char *name) {
    char path[512];
    size_t jb2_size = 0u;
    unsigned char *jb2;
    unsigned char *decoded;
    size_t stride = (QW_JBIG2_BENCH_WIDTH + 7u) / 8u;
    uint32_t width = 0u;
    uint32_t height = 0u;
    snprintf(path, sizeof(path), "%s/%s.jb2", data_dir(), name);
    jb2 = read_file(path, &jb2_size);
    CHECK(jb2 != NULL, "bench fixture readable");
    if (jb2 == NULL) {
        return;
    }
    decoded = (unsigned char *)malloc(stride * QW_JBIG2_BENCH_HEIGHT);
    CHECK(decoded != NULL, "bench buffer");
    if (decoded != NULL) {
        CHECK(qwjbig2_decode(jb2, jb2_size, QW_JBIG2_BENCH_WIDTH,
                                  QW_JBIG2_BENCH_HEIGHT, decoded,
                                  stride * QW_JBIG2_BENCH_HEIGHT, &width,
                                  &height) == QW_STATUS_OK,
              "bench fixture decodes");
        CHECK(width == QW_JBIG2_BENCH_WIDTH &&
                  height == QW_JBIG2_BENCH_HEIGHT,
              "bench fixture dimensions");
        CHECK(fnv1a64(decoded, stride * QW_JBIG2_BENCH_HEIGHT) ==
                  QW_JBIG2_BENCH_HASH,
              "bench fixture pixels");
        free(decoded);
    }
    free(jb2);
}

int main(void) {
    char symbol_jb2[512];
    char symbol_pbm[512];
    char header_jb2[512];
    char header_pbm[512];
    CHECK(qwjbig2_abi_version() == QUIREWISE_JBIG2_ABI_VERSION,
          "abi version");
    test_roundtrips();
    test_unsupported();
    test_mmr_stream();
    test_generic_region_clipped();
    fixture_path(symbol_jb2, sizeof(symbol_jb2), "symbol-dict.jb2");
    fixture_path(symbol_pbm, sizeof(symbol_pbm), "symbol-dict.pbm");
    test_fixture(symbol_jb2, symbol_pbm);
    fixture_path(header_jb2, sizeof(header_jb2), "file-header.jb2");
    fixture_path(header_pbm, sizeof(header_pbm), "file-header.pbm");
    test_fixture(header_jb2, header_pbm);
    test_bench_fixture("bench-baseline");
    test_bench_fixture("bench-template1");
    test_bench_fixture("bench-template2");
    test_bench_fixture("bench-template3");
    test_bench_fixture("bench-customat");
    test_bench_fixture("bench-tpgdon");
    test_bench_fixture("bench-striped");
    test_bench_fixture("bench-unknown-length");
    test_bench_fixture("bench-symbol-imports");
    test_bench_fixture("bench-symbol-manyrefs");
    test_bench_fixture("bench-symbol-empty");
    test_bench_fixture("bench-text-composite");
    test_bench_fixture("bench-text-transpose");
    test_bench_fixture("bench-symbol-refine");
    test_bench_fixture("bench-refine");
    test_bench_fixture("bench-symbolrefineone");
    test_bench_fixture("bench-symbolrefineseveral");
    test_bench_fixture("bench-symhuff-texthuff");
    test_bench_fixture("bench-symhuff-runcodes");
    test_bench_fixture("bench-halftone");
    test_bench_fixture("bench-symhuffrefineone");
    test_bench_fixture("bench-symhuffrefineseveral");
    test_bench_fixture("bench-globals");
    if (failures != 0) {
        fprintf(stderr, "%d jbig2 check(s) failed\n", failures);
        return 1;
    }
    printf("jbig2 checks passed\n");
    return 0;
}
