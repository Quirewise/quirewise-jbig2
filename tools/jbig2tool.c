/*
 * jbig2: a small command line front end for the standalone JBIG2 codec.
 *
 *   jbig2 info   <in.jb2>
 *   jbig2 decode <in.jb2> <out.pbm>
 *   jbig2 encode <in.pbm> <out.jb2>
 *   jbig2 --version
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "quirewise/jbig2/jbig2.h"

enum {
    JBIG2_EXIT_OK = 0,
    JBIG2_EXIT_USAGE = 2,
    JBIG2_EXIT_FORMAT = 4,
    JBIG2_EXIT_IO = 5,
    JBIG2_EXIT_RESOURCE = 6
};

static unsigned char *read_all(const char *path, size_t *out_size) {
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

static QwStatus write_all(const char *path, const void *data, size_t size) {
    FILE *file = fopen(path, "wb");
    int written;
    if (file == NULL) {
        return QW_STATUS_ERR_IO;
    }
    written = fwrite(data, 1, size, file) == size;
    if (fclose(file) != 0) {
        written = 0;
    }
    return written ? QW_STATUS_OK : QW_STATUS_ERR_IO;
}

/* Skips whitespace and '#' comments in a PBM header. */
static const unsigned char *pbm_skip(const unsigned char *cursor,
                                     const unsigned char *end) {
    while (cursor < end) {
        if (*cursor == '#') {
            while (cursor < end && *cursor != '\n') {
                cursor++;
            }
        } else if (*cursor == ' ' || *cursor == '\t' || *cursor == '\r' ||
                   *cursor == '\n') {
            cursor++;
        } else {
            break;
        }
    }
    return cursor;
}

static const unsigned char *pbm_number(const unsigned char *cursor,
                                       const unsigned char *end,
                                       unsigned *out) {
    unsigned value = 0;
    int digits = 0;
    cursor = pbm_skip(cursor, end);
    while (cursor < end && *cursor >= '0' && *cursor <= '9') {
        value = value * 10u + (unsigned)(*cursor - '0');
        cursor++;
        digits++;
    }
    if (!digits) {
        return NULL;
    }
    *out = value;
    return cursor;
}

static int decode_command(const char *input, const char *output) {
    size_t size = 0;
    unsigned char *data = read_all(input, &size);
    uint32_t width = 0;
    uint32_t height = 0;
    size_t stride;
    unsigned char *bits;
    char header[64];
    size_t header_size;
    QwStatus ok;

    if (data == NULL) {
        fprintf(stderr, "jbig2: cannot read %s\n", input);
        return JBIG2_EXIT_IO;
    }
    if (qwjbig2_probe(data, size, &width, &height) != QW_STATUS_OK) {
        fprintf(stderr, "jbig2: no page information segment in %s\n", input);
        free(data);
        return JBIG2_EXIT_FORMAT;
    }
    stride = qwjbig2_row_bytes(width);
    bits = (unsigned char *)malloc(stride * (size_t)height);
    if (bits == NULL) {
        free(data);
        return JBIG2_EXIT_RESOURCE;
    }
    ok = qwjbig2_decode(data, size, width, height, bits, stride * height,
                        NULL, NULL);
    free(data);
    if (ok != QW_STATUS_OK) {
        fprintf(stderr, "jbig2: cannot decode %s\n", input);
        free(bits);
        return JBIG2_EXIT_FORMAT;
    }
    header_size = (size_t)snprintf(header, sizeof(header), "P4\n%u %u\n", width,
                                   height);
    {
        size_t total = header_size + stride * (size_t)height;
        unsigned char *pbm = (unsigned char *)malloc(total);
        if (pbm == NULL) {
            free(bits);
            return JBIG2_EXIT_RESOURCE;
        }
        memcpy(pbm, header, header_size);
        memcpy(pbm + header_size, bits, stride * (size_t)height);
        ok = write_all(output, pbm, total);
        free(pbm);
    }
    free(bits);
    if (ok != QW_STATUS_OK) {
        fprintf(stderr, "jbig2: cannot write %s\n", output);
        return JBIG2_EXIT_IO;
    }
    return JBIG2_EXIT_OK;
}

static int encode_command(const char *input, const char *output) {
    size_t size = 0;
    unsigned char *data = read_all(input, &size);
    const unsigned char *cursor;
    const unsigned char *end;
    const unsigned char *raster;
    unsigned width = 0;
    unsigned height = 0;
    size_t stride;
    size_t bound;
    unsigned char *encoded;
    size_t encoded_size = 0;
    QwStatus ok;

    if (data == NULL) {
        fprintf(stderr, "jbig2: cannot read %s\n", input);
        return JBIG2_EXIT_IO;
    }
    end = data + size;
    cursor = data;
    if (size < 2 || cursor[0] != 'P' || cursor[1] != '4') {
        fprintf(stderr, "jbig2: %s is not a binary PBM (P4)\n", input);
        free(data);
        return JBIG2_EXIT_FORMAT;
    }
    cursor += 2;
    cursor = pbm_number(cursor, end, &width);
    if (cursor == NULL) {
        free(data);
        return JBIG2_EXIT_FORMAT;
    }
    cursor = pbm_number(cursor, end, &height);
    if (cursor == NULL || cursor >= end) {
        free(data);
        return JBIG2_EXIT_FORMAT;
    }
    /* Exactly one whitespace byte separates the header from the raster. */
    cursor++;
    raster = cursor;
    if (width == 0u || height == 0u) {
        free(data);
        return JBIG2_EXIT_FORMAT;
    }
    stride = qwjbig2_row_bytes((uint32_t)width);
    if (stride > SIZE_MAX / (size_t)height ||
        (size_t)(end - raster) < stride * (size_t)height) {
        fprintf(stderr, "jbig2: truncated PBM raster in %s\n", input);
        free(data);
        return JBIG2_EXIT_FORMAT;
    }
    bound = qwjbig2_encode_bound((uint32_t)width, (uint32_t)height);
    encoded = (unsigned char *)malloc(bound);
    if (encoded == NULL) {
        free(data);
        return JBIG2_EXIT_RESOURCE;
    }
    ok = qwjbig2_encode(raster, stride * (size_t)height, (uint32_t)width,
                        (uint32_t)height, encoded, bound, &encoded_size);
    free(data);
    if (ok != QW_STATUS_OK) {
        fprintf(stderr, "jbig2: cannot encode %s\n", input);
        free(encoded);
        return JBIG2_EXIT_FORMAT;
    }
    ok = write_all(output, encoded, encoded_size);
    free(encoded);
    if (ok != QW_STATUS_OK) {
        fprintf(stderr, "jbig2: cannot write %s\n", output);
        return JBIG2_EXIT_IO;
    }
    return JBIG2_EXIT_OK;
}

static int info_command(const char *input) {
    size_t size = 0;
    unsigned char *data = read_all(input, &size);
    uint32_t width = 0;
    uint32_t height = 0;
    if (data == NULL) {
        fprintf(stderr, "jbig2: cannot read %s\n", input);
        return JBIG2_EXIT_IO;
    }
    if (qwjbig2_probe(data, size, &width, &height) != QW_STATUS_OK) {
        fprintf(stderr, "jbig2: no page information segment in %s\n", input);
        free(data);
        return JBIG2_EXIT_FORMAT;
    }
    free(data);
    printf("%u %u\n", width, height);
    return JBIG2_EXIT_OK;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr,
                "usage: jbig2 info <in.jb2>\n"
                "       jbig2 decode <in.jb2> <out.pbm>\n"
                "       jbig2 encode <in.pbm> <out.jb2>\n"
                "       jbig2 --version\n");
        return JBIG2_EXIT_USAGE;
    }
    if (strcmp(argv[1], "--version") == 0) {
        printf("jbig2 0.9.0 (abi %u)\n", (unsigned)qwjbig2_abi_version());
        return JBIG2_EXIT_OK;
    }
    if (strcmp(argv[1], "info") == 0 && argc == 3) {
        return info_command(argv[2]);
    }
    if (strcmp(argv[1], "decode") == 0 && argc == 4) {
        return decode_command(argv[2], argv[3]);
    }
    if (strcmp(argv[1], "encode") == 0 && argc == 4) {
        return encode_command(argv[2], argv[3]);
    }
    fprintf(stderr, "jbig2: unknown command or argument count\n");
    return JBIG2_EXIT_USAGE;
}
