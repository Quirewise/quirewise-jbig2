/*
 * ITU-T T.4/T.6 fax codec. Decoding covers the complete two-dimensional mode
 * set; encoding emits horizontal-mode pairs so the encoder stays small and
 * deterministic. No external dependency.
 */

#include "internal/mmr.h"

#include <string.h>


#define QW_MMR_MAX_DIMENSION 262144u
#define QW_MMR_MAX_PAST_END_BITS 64u

typedef struct QwMmrCode {
    uint16_t code;
    uint8_t bits;
    uint16_t run;
} QwMmrCode;

#include "mmr_tables.inc"

enum {
    QW_MMR_MODE_PASS = 0,
    QW_MMR_MODE_HORIZONTAL = 1,
    QW_MMR_MODE_V0 = 2,
    QW_MMR_MODE_VR1 = 3,
    QW_MMR_MODE_VR2 = 4,
    QW_MMR_MODE_VR3 = 5,
    QW_MMR_MODE_VL1 = 6,
    QW_MMR_MODE_VL2 = 7,
    QW_MMR_MODE_VL3 = 8
};

typedef struct QwMmrModeCode {
    uint8_t bits;
    uint8_t code;
    uint8_t mode;
} QwMmrModeCode;

static const QwMmrModeCode qw_mmr_modes[] = {
    {4u, 0x1u, QW_MMR_MODE_PASS},
    {3u, 0x1u, QW_MMR_MODE_HORIZONTAL},
    {1u, 0x1u, QW_MMR_MODE_V0},
    {3u, 0x3u, QW_MMR_MODE_VR1},
    {6u, 0x3u, QW_MMR_MODE_VR2},
    {7u, 0x3u, QW_MMR_MODE_VR3},
    {3u, 0x2u, QW_MMR_MODE_VL1},
    {6u, 0x2u, QW_MMR_MODE_VL2},
    {7u, 0x2u, QW_MMR_MODE_VL3}};

typedef struct QwMmrBits {
    const uint8_t *data;
    size_t size;
    size_t position;
} QwMmrBits;

size_t qwjbig2_mmr_row_bytes(uint32_t width) {
    return ((size_t)width + 7u) / 8u;
}

static int qw_mmr_dimensions_ok(uint32_t width, uint32_t height) {
    return width > 0u && height > 0u && width <= QW_MMR_MAX_DIMENSION &&
           height <= QW_MMR_MAX_DIMENSION;
}


static int qw_mmr_bit(const uint8_t *row, uint32_t x) {
    return (int)((row[x >> 3] >> (7u - (x & 7u))) & 1u);
}

static void qw_mmr_fill(uint8_t *row, uint32_t start, uint32_t end,
                          int color) {
    uint32_t x;
    if (color == 0 || end <= start) {
        return;
    }
    for (x = start; x < end; x++) {
        row[x >> 3] |= (uint8_t)(0x80u >> (x & 7u));
    }
}

/* Reads `count` bits; bits past the end read as zero (fax padding). */
static int qw_mmr_peek(const QwMmrBits *bits, unsigned count,
                         uint32_t *value) {
    uint32_t result = 0;
    unsigned i;
    if (count > 32u || bits->position + count > bits->size * 8u +
                                                    QW_MMR_MAX_PAST_END_BITS) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        size_t bit = bits->position + i;
        uint32_t one = 0u;
        if (bit < bits->size * 8u) {
            one = (uint32_t)((bits->data[bit >> 3] >> (7u - (bit & 7u))) & 1u);
        }
        result = (result << 1) | one;
    }
    *value = result;
    return 1;
}

static int qw_mmr_decode_run(QwMmrBits *bits, int black,
                               uint32_t *out_run) {
    const QwMmrCode *table =
        black ? qw_mmr_black_codes : qw_mmr_white_codes;
    size_t count = black ? sizeof(qw_mmr_black_codes) /
                               sizeof(qw_mmr_black_codes[0])
                         : sizeof(qw_mmr_white_codes) /
                               sizeof(qw_mmr_white_codes[0]);
    uint64_t total = 0;
    int guard = 0;
    for (;;) {
        uint32_t window = 0;
        size_t i;
        int found = 0;
        if (!qw_mmr_peek(bits, 13u, &window)) {
            return 0;
        }
        for (i = 0; i < count; i++) {
            const QwMmrCode *code = &table[i];
            if (code->bits > 13u) {
                continue;
            }
            if ((window >> (13u - code->bits)) == code->code) {
                bits->position += code->bits;
                total += code->run;
                if (code->run < 64u) {
                    found = 2;
                } else {
                    found = 1;
                }
                break;
            }
        }
        if (found == 0) {
            return 0;
        }
        if (found == 2) {
            break;
        }
        if (++guard > 64) {
            return 0;
        }
    }
    if (total > 0xFFFFFFFFull) {
        return 0;
    }
    *out_run = (uint32_t)total;
    return 1;
}

static int qw_mmr_decode_mode(QwMmrBits *bits, int *mode) {
    uint32_t window = 0;
    size_t i;
    if (!qw_mmr_peek(bits, 7u, &window)) {
        return 0;
    }
    for (i = 0; i < sizeof(qw_mmr_modes) / sizeof(qw_mmr_modes[0]); i++) {
        const QwMmrModeCode *code = &qw_mmr_modes[i];
        if ((window >> (7u - code->bits)) == code->code) {
            bits->position += code->bits;
            *mode = code->mode;
            return 1;
        }
    }
    return 0;
}

/* First changing element right of a0 whose new colour differs from `color`. */
static int32_t qw_mmr_b1(const uint8_t *reference, uint32_t width,
                           int32_t a0, int color) {
    int32_t p;
    for (p = a0 + 1; p < (int32_t)width; p++) {
        int left = p == 0 ? 0 : qw_mmr_bit(reference, (uint32_t)(p - 1));
        int here = qw_mmr_bit(reference, (uint32_t)p);
        if (here != left && here != color) {
            return p;
        }
    }
    return (int32_t)width;
}

/* Next changing element after b1, regardless of colour. */
static int32_t qw_mmr_b2(const uint8_t *reference, uint32_t width,
                           int32_t b1) {
    int32_t p;
    for (p = b1 + 1; p < (int32_t)width; p++) {
        int left = qw_mmr_bit(reference, (uint32_t)(p - 1));
        int here = qw_mmr_bit(reference, (uint32_t)p);
        if (here != left) {
            return p;
        }
    }
    return (int32_t)width;
}

/* Decodes one two-dimensional line against the reference line. */
static int qw_mmr_decode_2d_line(QwMmrBits *bits, uint8_t *current,
                                   const uint8_t *reference, uint32_t width) {
    int32_t a0 = -1;
    int color = 0;
    int guard = 0;
    while (a0 < (int32_t)width) {
        int32_t b1;
        int32_t b2;
        int32_t a1;
        int mode = 0;
        if (++guard > (int32_t)width + 8) {
            return 0;
        }
        if (reference == NULL) {
            b1 = (int32_t)width;
            b2 = (int32_t)width;
        } else {
            b1 = qw_mmr_b1(reference, width, a0, color);
            b2 = qw_mmr_b2(reference, width, b1);
        }
        if (!qw_mmr_decode_mode(bits, &mode)) {
            return 0;
        }
        if (mode == QW_MMR_MODE_PASS) {
            if (b2 <= a0) {
                return 0;
            }
            /* The skipped interval keeps the current colour; paint it,
             * because the row buffer starts out white. */
            qw_mmr_fill(current, a0 < 0 ? 0u : (uint32_t)a0,
                          (uint32_t)b2, color);
            a0 = b2;
            continue;
        }
        if (mode == QW_MMR_MODE_HORIZONTAL) {
            uint32_t run1 = 0;
            uint32_t run2 = 0;
            uint32_t start;
            uint32_t a1u;
            uint32_t a2u;
            if (!qw_mmr_decode_run(bits, color, &run1) ||
                !qw_mmr_decode_run(bits, color == 0 ? 1 : 0, &run2)) {
                return 0;
            }
            if (run1 > width || run2 > width) {
                return 0;
            }
            start = a0 < 0 ? 0u : (uint32_t)a0;
            a1u = start + run1;
            a2u = a1u + run2;
            if (a2u > width || a1u > width || a2u <= start) {
                return 0;
            }
            qw_mmr_fill(current, start, a1u, color);
            qw_mmr_fill(current, a1u, a2u, color == 0 ? 1 : 0);
            a0 = (int32_t)a2u;
            continue;
        }
        {
            int32_t delta = 0;
            switch (mode) {
            case QW_MMR_MODE_V0:
                delta = 0;
                break;
            case QW_MMR_MODE_VR1:
                delta = 1;
                break;
            case QW_MMR_MODE_VR2:
                delta = 2;
                break;
            case QW_MMR_MODE_VR3:
                delta = 3;
                break;
            case QW_MMR_MODE_VL1:
                delta = -1;
                break;
            case QW_MMR_MODE_VL2:
                delta = -2;
                break;
            case QW_MMR_MODE_VL3:
                delta = -3;
                break;
            default:
                return 0;
            }
            a1 = b1 + delta;
            if (a1 <= a0 || a1 > (int32_t)width) {
                return 0;
            }
            qw_mmr_fill(current, a0 < 0 ? 0u : (uint32_t)a0, (uint32_t)a1,
                          color);
            color = color == 0 ? 1 : 0;
            a0 = a1;
        }
    }
    return a0 == (int32_t)width;
}

int qwjbig2_mmr_g4_decode(const uint8_t *data, size_t size, uint32_t width,
                           uint32_t height, uint8_t *out,
                           size_t out_capacity) {
    QwMmrBits bits;
    uint32_t row;
    size_t stride;
    if (data == NULL || out == NULL || !qw_mmr_dimensions_ok(width, height)) {
        return 0;
    }
    stride = qwjbig2_mmr_row_bytes(width);
    if (out_capacity < stride * (size_t)height) {
        return 0;
    }
    memset(out, 0, stride * (size_t)height);
    bits.data = data;
    bits.size = size;
    bits.position = 0;
    for (row = 0; row < height; row++) {
        const uint8_t *reference =
            row == 0u ? NULL : out + (size_t)(row - 1u) * stride;
        if (!qw_mmr_decode_2d_line(&bits, out + (size_t)row * stride,
                                     reference, width)) {
            return 0;
        }
    }
    return 1;
}

/* Skips a T.4 EOL marker (eleven or more zeros followed by a one). TIFF
 * writers pad rows to byte boundaries before the marker, so up to seven extra
 * zero bits may precede it. */

/* Decodes one one-dimensional (run-coded) line. */


/* T.4 two-dimensional (K > 0): every line starts with an EOL marker and a
 * one-bit line-type flag (1 = one-dimensional, 0 = two-dimensional). */

/* ------------------------------------------------------------- encoding --- */

typedef struct QwMmrWriter {
    uint8_t *data;
    size_t capacity;
    size_t bits;
} QwMmrWriter;

static int qw_mmr_put_bits(QwMmrWriter *writer, uint32_t value,
                             unsigned count) {
    unsigned i;
    for (i = 0; i < count; i++) {
        size_t position = writer->bits + i;
        uint32_t one = (value >> (count - 1u - i)) & 1u;
        if (position >> 3 >= writer->capacity) {
            return 0;
        }
        if (one != 0u) {
            writer->data[position >> 3] |=
                (uint8_t)(0x80u >> (position & 7u));
        }
    }
    writer->bits += count;
    return 1;
}

static int qw_mmr_put_run(QwMmrWriter *writer, int black,
                            uint32_t run) {
    const QwMmrCode *table =
        black ? qw_mmr_black_codes : qw_mmr_white_codes;
    size_t count = black ? sizeof(qw_mmr_black_codes) /
                               sizeof(qw_mmr_black_codes[0])
                         : sizeof(qw_mmr_white_codes) /
                               sizeof(qw_mmr_white_codes[0]);
    while (run >= 64u) {
        uint16_t best = 0;
        size_t i;
        for (i = 0; i < count; i++) {
            const QwMmrCode *code = &table[i];
            if (code->run >= 64u && code->run <= run &&
                (best == 0u || code->run > best)) {
                best = code->run;
                if (code->run == run) {
                    break;
                }
            }
        }
        if (best == 0u) {
            return 0;
        }
        for (i = 0; i < count; i++) {
            if (table[i].run == best) {
                if (!qw_mmr_put_bits(writer, table[i].code,
                                       table[i].bits)) {
                    return 0;
                }
                break;
            }
        }
        run -= best;
    }
    {
        size_t i;
        for (i = 0; i < count; i++) {
            if (table[i].run == run) {
                return qw_mmr_put_bits(writer, table[i].code, table[i].bits);
            }
        }
    }
    return 0;
}

size_t qwjbig2_mmr_g4_bound(uint32_t width, uint32_t height) {
    if (!qw_mmr_dimensions_ok(width, height)) {
        return 0u;
    }
    /* Horizontal pairs cost at most 3 + 13 + 13 bits per advance; a pair
     * always advances by at least one pixel. Two bytes per pixel plus slack is
     * a safe, simple bound. */
    return ((size_t)width * 2u + 16u) * (size_t)height;
}



int qwjbig2_mmr_g4_encode(const uint8_t *bits, size_t bits_size,
                           uint32_t width, uint32_t height, uint8_t *out,
                           size_t out_capacity, size_t *out_size) {
    QwMmrWriter writer;
    size_t stride;
    uint32_t row;
    if (bits == NULL || out == NULL || out_size == NULL ||
        !qw_mmr_dimensions_ok(width, height)) {
        return 0;
    }
    stride = qwjbig2_mmr_row_bytes(width);
    if (bits_size < stride * (size_t)height) {
        return 0;
    }
    writer.data = out;
    writer.capacity = out_capacity;
    writer.bits = 0;
    memset(out, 0, out_capacity);
    for (row = 0; row < height; row++) {
        const uint8_t *current = bits + (size_t)row * stride;
        uint32_t x = 0;
        while (x < width) {
            uint32_t run1 = 0;
            uint32_t run2 = 0;
            uint32_t y = x;
            /* At the start of a pair the writer is always white; a black
             * first pixel is coded as a zero-length white run. */
            while (y < width && qw_mmr_bit(current, y) == 0) {
                y++;
            }
            run1 = y - x;
            {
                uint32_t z = y;
                while (z < width && qw_mmr_bit(current, z) == 1) {
                    z++;
                }
                run2 = z - y;
                y = z;
            }
            if (run1 == 0u && run2 == 0u) {
                return 0;
            }
            if (!qw_mmr_put_bits(&writer, 0x1u, 3u) /* horizontal */ ||
                !qw_mmr_put_run(&writer, 0, run1) ||
                !qw_mmr_put_run(&writer, 1, run2)) {
                return 0;
            }
            x = y;
        }
    }
    if (writer.bits > out_capacity * 8u) {
        return 0;
    }
    *out_size = (writer.bits + 7u) / 8u;
    return 1;
}


