/* Generic-region coding: template context construction, MQ/MMR decoding,
 * adaptive template locations, TPGDON and the matching MQ encoder. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "internal/jbig2_internal.h"
#include "internal/mmr.h"

/* ------------------------------------------------------- generic templates */

/*
 * Template 0 context construction, matching the sliding-window formulation in
 * T.88 6.2.5 and the reference decoders: four decoded pixels of the current
 * row in bits 0-3, A1(3,-1) in bit 4, five pixels of row y-1 in bits 5-9,
 * A2(-3,-1) in bit 10, A3(2,-2) in bit 11, three pixels of row y-2 in bits
 * 12-14 and A4(-2,-2) in bit 15. Only the nominal adaptive template locations
 * are supported; the decoder rejects other locations.
 */

typedef struct {
    uint32_t context;
    uint32_t line_m1;
    uint32_t line_m2;
} QwJb2Template0Row;

static void qw_jb2_template0_init_row(QwJb2Template0Row *row,
                                      const uint8_t *line1,
                                      const uint8_t *line2) {
    row->line_m1 = line1 != NULL ? line1[0] : 0u;
    row->line_m2 = line2 != NULL ? ((uint32_t)line2[0] << 6) : 0u;
    row->context = (row->line_m1 & 0x7F0u) | (row->line_m2 & 0xF800u);
}

static void qw_jb2_template0_refill(QwJb2Template0Row *row,
                                    const uint8_t *line1, const uint8_t *line2,
                                    uint32_t x, uint32_t width) {
    if (line1 != NULL) {
        row->line_m1 = (row->line_m1 << 8) |
                       ((x + 8u < width) ? line1[(x >> 3) + 1u] : 0u);
    }
    if (line2 != NULL) {
        row->line_m2 = (row->line_m2 << 8) |
                       ((x + 8u < width)
                            ? ((uint32_t)line2[(x >> 3) + 1u] << 6)
                            : 0u);
    }
}

static uint32_t qw_jb2_template0_step(QwJb2Template0Row *row, uint32_t index,
                                      int bit) {
    row->context = ((row->context & 0x7BF7u) << 1) | (uint32_t)bit |
                   ((row->line_m1 >> (7u - index)) & 0x10u) |
                   ((row->line_m2 >> (7u - index)) & 0x800u);
    return row->context;
}

/* Generic-region pixel fetch used by the per-pixel decoder (templates 1-3,
 * custom adaptive templates and TPGDON). Coordinates may be outside the
 * bitmap and read as zero. */
static int qw_jb2_generic_pixel(const uint8_t *bits, size_t stride,
                                uint32_t width, uint32_t height, long x,
                                long y) {
    if (x < 0 || y < 0 || (uint32_t)x >= width || (uint32_t)y >= height) {
        return 0;
    }
    return (bits[(size_t)y * stride + (size_t)x / 8u] >>
            (7u - ((unsigned)x & 7u))) &
           1;
}

static uint32_t qw_jb2_generic_context(const uint8_t *bits, size_t stride,
                                       uint32_t width, uint32_t height,
                                       uint32_t x, uint32_t y,
                                       int template_id, const int atx[4],
                                       const int aty[4]) {
    uint32_t context = 0u;
    long px = (long)x;
    long py = (long)y;
#define QW_JB2_PIX(dx, dy)                                                     \
    ((uint32_t)qw_jb2_generic_pixel(bits, stride, width, height, px + (dx),    \
                                    py + (dy)))
    switch (template_id) {
    case 0:
        context |= QW_JB2_PIX(-1, 0) << 0;
        context |= QW_JB2_PIX(-2, 0) << 1;
        context |= QW_JB2_PIX(-3, 0) << 2;
        context |= QW_JB2_PIX(-4, 0) << 3;
        context |= (uint32_t)qw_jb2_generic_pixel(bits, stride, width, height,
                                                  px + atx[0], py + aty[0])
                   << 4;
        context |= QW_JB2_PIX(2, -1) << 5;
        context |= QW_JB2_PIX(1, -1) << 6;
        context |= QW_JB2_PIX(0, -1) << 7;
        context |= QW_JB2_PIX(-1, -1) << 8;
        context |= QW_JB2_PIX(-2, -1) << 9;
        context |= (uint32_t)qw_jb2_generic_pixel(bits, stride, width, height,
                                                  px + atx[1], py + aty[1])
                   << 10;
        context |= (uint32_t)qw_jb2_generic_pixel(bits, stride, width, height,
                                                  px + atx[2], py + aty[2])
                   << 11;
        context |= QW_JB2_PIX(1, -2) << 12;
        context |= QW_JB2_PIX(0, -2) << 13;
        context |= QW_JB2_PIX(-1, -2) << 14;
        context |= (uint32_t)qw_jb2_generic_pixel(bits, stride, width, height,
                                                  px + atx[3], py + aty[3])
                   << 15;
        break;
    case 1:
        context |= QW_JB2_PIX(-1, 0) << 0;
        context |= QW_JB2_PIX(-2, 0) << 1;
        context |= QW_JB2_PIX(-3, 0) << 2;
        context |= (uint32_t)qw_jb2_generic_pixel(bits, stride, width, height,
                                                  px + atx[0], py + aty[0])
                   << 3;
        context |= QW_JB2_PIX(2, -1) << 4;
        context |= QW_JB2_PIX(1, -1) << 5;
        context |= QW_JB2_PIX(0, -1) << 6;
        context |= QW_JB2_PIX(-1, -1) << 7;
        context |= QW_JB2_PIX(-2, -1) << 8;
        context |= QW_JB2_PIX(2, -2) << 9;
        context |= QW_JB2_PIX(1, -2) << 10;
        context |= QW_JB2_PIX(0, -2) << 11;
        context |= QW_JB2_PIX(-1, -2) << 12;
        break;
    case 2:
        context |= QW_JB2_PIX(-1, 0) << 0;
        context |= QW_JB2_PIX(-2, 0) << 1;
        context |= (uint32_t)qw_jb2_generic_pixel(bits, stride, width, height,
                                                  px + atx[0], py + aty[0])
                   << 2;
        context |= QW_JB2_PIX(1, -1) << 3;
        context |= QW_JB2_PIX(0, -1) << 4;
        context |= QW_JB2_PIX(-1, -1) << 5;
        context |= QW_JB2_PIX(-2, -1) << 6;
        context |= QW_JB2_PIX(1, -2) << 7;
        context |= QW_JB2_PIX(0, -2) << 8;
        context |= QW_JB2_PIX(-1, -2) << 9;
        break;
    case 3:
        context |= QW_JB2_PIX(-1, 0) << 0;
        context |= QW_JB2_PIX(-2, 0) << 1;
        context |= QW_JB2_PIX(-3, 0) << 2;
        context |= QW_JB2_PIX(-4, 0) << 3;
        context |= (uint32_t)qw_jb2_generic_pixel(bits, stride, width, height,
                                                  px + atx[0], py + aty[0])
                   << 4;
        context |= QW_JB2_PIX(1, -1) << 5;
        context |= QW_JB2_PIX(0, -1) << 6;
        context |= QW_JB2_PIX(-1, -1) << 7;
        context |= QW_JB2_PIX(-2, -1) << 8;
        context |= QW_JB2_PIX(-3, -1) << 9;
        break;
    default:
        break;
    }
#undef QW_JB2_PIX
    return context;
}

QW_JB2_LOCAL int qw_jb2_decode_generic_mq(
    QwJb2MqDecoder *mq, QwJb2Context *contexts, uint32_t width,
    uint32_t height, uint8_t *out, size_t stride, int template_id,
    const int atx[4], const int aty[4], int tpgdon) {
    uint32_t y;
    int ltp = 0;
    memset(out, 0, stride * height);
    for (y = 0; y < height; y++) {
        if (tpgdon) {
            int sltp = qw_jb2_mq_decode(mq, &contexts[0x9B25]);
            ltp ^= sltp;
            if (ltp) {
                if (y > 0u) {
                    memcpy(out + (size_t)y * stride,
                           out + (size_t)(y - 1u) * stride, stride);
                }
                continue;
            }
        }
        {
            uint32_t x;
            for (x = 0; x < width; x++) {
                uint32_t context = qw_jb2_generic_context(
                    out, stride, width, height, x, y, template_id, atx, aty);
                int bit = qw_jb2_mq_decode(mq, &contexts[context]);
                if (bit) {
                    out[(size_t)y * stride + (size_t)x / 8u] |=
                        (uint8_t)(0x80u >> (x & 7u));
                }
            }
        }
    }
    return 1;
}

static int qw_jb2_decode_generic_pixel(const uint8_t *data, size_t size,
                                       uint32_t width, uint32_t height,
                                       uint8_t *out, size_t stride,
                                       int template_id, const int atx[4],
                                       const int aty[4], int tpgdon) {
    QwJb2Context *contexts =
        (QwJb2Context *)calloc(QW_JB2_MAX_CONTEXTS, sizeof(QwJb2Context));
    QwJb2MqDecoder mq;
    int ok;
    if (contexts == NULL) {
        return 0;
    }
    qw_jb2_mq_init(&mq, data, size);
    ok = qw_jb2_decode_generic_mq(&mq, contexts, width, height, out, stride,
                                  template_id, atx, aty, tpgdon);
    free(contexts);
    return ok;
}

QW_JB2_LOCAL int qw_jb2_decode_generic(const uint8_t *data, size_t size,
                                 uint32_t width, uint32_t height,
                                 uint8_t *out, size_t stride, int mmr,
                                 int template_id, const int atx[4],
                                 const int aty[4], int tpgdon) {
    if (width == 0u || height == 0u) {
        return 0;
    }
    if (mmr) {
        if (template_id != 0) {
            return 0;
        }
        return qwjbig2_mmr_g4_decode(data, size, width, height, out,
                                      stride * height);
    }
    if (template_id != 0 || tpgdon || atx[0] != 3 || aty[0] != -1 ||
        atx[1] != -3 || aty[1] != -1 || atx[2] != 2 || aty[2] != -2 ||
        atx[3] != -2 || aty[3] != -2) {
        return qw_jb2_decode_generic_pixel(data, size, width, height, out,
                                           stride, template_id, atx, aty,
                                           tpgdon);
    }
    {
        QwJb2Context *contexts = (QwJb2Context *)calloc(
            QW_JB2_MAX_CONTEXTS, sizeof(QwJb2Context));
        QwJb2MqDecoder mq;
        uint32_t y;
        if (contexts == NULL) {
            return 0;
        }
        memset(out, 0, stride * height);
        qw_jb2_mq_init(&mq, data, size);
        for (y = 0; y < height; y++) {
            const uint8_t *line1 = y >= 1u ? out + (size_t)(y - 1u) * stride
                                           : NULL;
            const uint8_t *line2 = y >= 2u ? out + (size_t)(y - 2u) * stride
                                           : NULL;
            QwJb2Template0Row row;
            uint32_t x;
            qw_jb2_template0_init_row(&row, line1, line2);
            for (x = 0; x < width; x += 8u) {
                uint32_t count = width - x < 8u ? width - x : 8u;
                uint8_t result = 0u;
                uint32_t minor;
                qw_jb2_template0_refill(&row, line1, line2, x, width);
                for (minor = 0; minor < count; minor++) {
                    int bit = qw_jb2_mq_decode(&mq, &contexts[row.context]);
                    result |= (uint8_t)(bit << (7u - minor));
                    qw_jb2_template0_step(&row, minor, bit);
                }
                out[(size_t)y * stride + (x >> 3)] = result;
            }
        }
        free(contexts);
    }
    return 1;
}

QW_JB2_LOCAL int qw_jb2_encode_generic(const uint8_t *bits, size_t stride,
                                 uint32_t width, uint32_t height, uint8_t *out,
                                 size_t capacity, size_t *out_size) {
    QwJb2Context *contexts;
    QwJb2MqEncoder mq;
    uint32_t y;
    if (capacity < 2u) {
        return 0;
    }
    contexts = (QwJb2Context *)calloc(QW_JB2_MAX_CONTEXTS,
                                      sizeof(QwJb2Context));
    if (contexts == NULL) {
        return 0;
    }
    memset(&mq, 0, sizeof(mq));
    mq.out = out;
    mq.capacity = capacity;
    mq.a = 0x8000u;
    mq.ct = 13;
    mq.last = 0xFFu;
    for (y = 0; y < height; y++) {
        const uint8_t *line1 =
            y >= 1u ? bits + (size_t)(y - 1u) * stride : NULL;
        const uint8_t *line2 =
            y >= 2u ? bits + (size_t)(y - 2u) * stride : NULL;
        QwJb2Template0Row row;
        uint32_t x;
        qw_jb2_template0_init_row(&row, line1, line2);
        for (x = 0; x < width; x += 8u) {
            uint32_t count = width - x < 8u ? width - x : 8u;
            uint32_t minor;
            qw_jb2_template0_refill(&row, line1, line2, x, width);
            for (minor = 0; minor < count; minor++) {
                int bit = (bits[(size_t)y * stride + ((x + minor) >> 3)] >>
                           (7u - ((x + minor) & 7u))) &
                          1;
                qw_jb2_mq_encode(&mq, &contexts[row.context], bit);
                qw_jb2_template0_step(&row, minor, bit);
            }
        }
    }
    free(contexts);
    if (!qw_jb2_mq_flush(&mq) || mq.overflow) {
        return 0;
    }
    *out_size = mq.size;
    return 1;
}
