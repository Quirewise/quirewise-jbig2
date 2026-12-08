/*
 * JBIG2 generic-region codec.
 *
 * References: ITU-T Recommendation T.88 (02/2000), clauses 6.2 (generic
 * region decoding), 7.2 (segment headers), 7.4.6 (generic region segment
 * syntax), 7.4.8 (page information) and Annex E (MQ arithmetic coder).
 *
 * The MQ probability estimation table and the register procedures follow
 * Annex E; the generic-region context is gathered in reading order over the
 * template pixels (see the worked example in 6.2.5.7).
 */

#include "quirewise/jbig2/jbig2.h"

#include <stdlib.h>
#ifdef QW_JB2_DEBUG
#include <stdio.h>
#endif
#include <string.h>

#include "internal/mmr.h"

#define QW_JB2_MAX_CONTEXTS 65536u
#define QW_JB2_ENCODE_PAD 4096u

/* ---------------------------------------------------------------- MQ coder */

typedef struct {
    uint16_t qe;
    uint8_t nmps;
    uint8_t nlps;
    uint8_t switch_mps;
} QwJb2State;

static const QwJb2State qw_jb2_states[47] = {
    {0x5601, 1, 1, 1},   {0x3401, 2, 6, 0},   {0x1801, 3, 9, 0},
    {0x0AC1, 4, 12, 0},  {0x0521, 5, 29, 0},  {0x0221, 38, 33, 0},
    {0x5601, 7, 6, 1},   {0x5401, 8, 14, 0},  {0x4801, 9, 14, 0},
    {0x3801, 10, 14, 0}, {0x3001, 11, 17, 0}, {0x2401, 12, 18, 0},
    {0x1C01, 13, 20, 0}, {0x1601, 29, 21, 0}, {0x5601, 15, 14, 1},
    {0x5401, 16, 14, 0}, {0x5101, 17, 15, 0}, {0x4801, 18, 16, 0},
    {0x3801, 19, 17, 0}, {0x3401, 20, 18, 0}, {0x3001, 21, 19, 0},
    {0x2801, 22, 19, 0}, {0x2401, 23, 20, 0}, {0x2201, 24, 21, 0},
    {0x1C01, 25, 22, 0}, {0x1801, 26, 23, 0}, {0x1601, 27, 24, 0},
    {0x1401, 28, 25, 0}, {0x1201, 29, 26, 0}, {0x1101, 30, 27, 0},
    {0x0AC1, 31, 28, 0}, {0x09C1, 32, 29, 0}, {0x08A1, 33, 30, 0},
    {0x0521, 34, 31, 0}, {0x0441, 35, 32, 0}, {0x02A1, 36, 33, 0},
    {0x0221, 37, 34, 0}, {0x0141, 38, 35, 0}, {0x0111, 39, 36, 0},
    {0x0085, 40, 37, 0}, {0x0049, 41, 38, 0}, {0x0025, 42, 39, 0},
    {0x0015, 43, 40, 0}, {0x0009, 44, 41, 0}, {0x0005, 45, 42, 0},
    {0x0001, 45, 43, 0}, {0x5601, 46, 46, 0}};

typedef struct {
    uint8_t index;
    uint8_t mps;
} QwJb2Context;

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t pos;
    uint32_t next_word;
    size_t next_word_bytes;
    uint32_t c;
    uint16_t a;
    int ct;
} QwJb2MqDecoder;

static void qw_jb2_get_word(QwJb2MqDecoder *mq) {
    size_t available = mq->size > mq->pos ? mq->size - mq->pos : 0u;
    size_t count = available > 4u ? 4u : available;
    uint32_t value = 0u;
    size_t index;
    for (index = 0; index < count; index++) {
        value |= (uint32_t)mq->data[mq->pos + index] << (24u - 8u * index);
    }
    mq->next_word = value;
    mq->next_word_bytes = count;
    mq->pos += count;
}

static void qw_jb2_bytein(QwJb2MqDecoder *mq) {
    uint32_t word = mq->next_word;
    size_t bytes = mq->next_word_bytes;
    if (bytes == 0u) {
        qw_jb2_get_word(mq);
        word = mq->next_word;
        bytes = mq->next_word_bytes;
        if (bytes == 0u) {
            mq->next_word = 0xFF900000u;
            mq->next_word_bytes = 2u;
            mq->c += 0xFF00u;
            mq->ct = 8;
            return;
        }
    }
    {
        uint8_t b = (uint8_t)(word >> 24);
        if (b == 0xFFu) {
            if (bytes <= 1u) {
                qw_jb2_get_word(mq);
                word = mq->next_word;
                bytes = mq->next_word_bytes;
                if (bytes == 0u) {
                    mq->next_word = 0xFF900000u;
                    mq->next_word_bytes = 2u;
                    mq->c += 0xFF00u;
                    mq->ct = 8;
                    return;
                }
                {
                    uint8_t b1 = (uint8_t)(word >> 24);
                    if (b1 > 0x8Fu) {
                        mq->ct = 8;
                        mq->next_word = 0xFF000000u | (word >> 8);
                        mq->next_word_bytes = 2u;
                        mq->pos -= 1u;
                    } else {
                        mq->c += 0xFE00u - ((uint32_t)b1 << 9);
                        mq->ct = 7;
                    }
                }
            } else {
                uint8_t b1 = (uint8_t)((word >> 16) & 0xFFu);
                if (b1 > 0x8Fu) {
                    mq->ct = 8;
                } else {
                    mq->next_word_bytes = bytes - 1u;
                    mq->next_word = word << 8;
                    mq->c += 0xFE00u - ((uint32_t)b1 << 9);
                    mq->ct = 7;
                }
            }
        } else {
            mq->next_word = word << 8;
            mq->next_word_bytes = bytes - 1u;
            if (mq->next_word_bytes == 0u) {
                qw_jb2_get_word(mq);
                if (mq->next_word_bytes == 0u) {
                    mq->next_word = 0xFF900000u;
                    mq->next_word_bytes = 2u;
                    mq->c += 0xFF00u;
                    mq->ct = 8;
                    return;
                }
            }
            b = (uint8_t)(mq->next_word >> 24);
            mq->c += 0xFF00u - ((uint32_t)b << 8);
            mq->ct = 8;
        }
    }
}

static void qw_jb2_mq_init(QwJb2MqDecoder *mq, const uint8_t *data,
                           size_t size) {
    memset(mq, 0, sizeof(*mq));
    mq->data = data;
    mq->size = size;
    qw_jb2_get_word(mq);
    mq->c = (~(mq->next_word >> 8)) & 0xFF0000u;
    qw_jb2_bytein(mq);
    mq->c <<= 7;
    mq->ct -= 7;
    mq->a = 0x8000u;
}

static void qw_jb2_mq_renorm(QwJb2MqDecoder *mq) {
    do {
        if (mq->ct == 0) {
            qw_jb2_bytein(mq);
        }
        mq->a = (uint16_t)(mq->a << 1);
        mq->c <<= 1;
        mq->ct--;
    } while ((mq->a & 0x8000u) == 0u);
}

static int qw_jb2_mq_decode(QwJb2MqDecoder *mq, QwJb2Context *context) {
    const QwJb2State *state = &qw_jb2_states[context->index];
    uint16_t qe = state->qe;
    mq->a = (uint16_t)(mq->a - qe);
    if ((mq->c >> 16) < mq->a) {
        if ((mq->a & 0x8000u) != 0u) {
            return context->mps;
        }
        /* MPS_EXCHANGE (Figure E.16). The interval stays A; only the
         * probability state changes before renormalisation. */
        if (mq->a < qe) {
            int decision = 1 - context->mps;
            if (state->switch_mps) {
                context->mps = (uint8_t)decision;
            }
            context->index = state->nlps;
            qw_jb2_mq_renorm(mq);
            return decision;
        }
        context->index = state->nmps;
        qw_jb2_mq_renorm(mq);
        return context->mps;
    }
    mq->c -= (uint32_t)mq->a << 16;
    /* LPS_EXCHANGE (Figure E.17). */
    if (mq->a < qe) {
        context->index = state->nmps;
        mq->a = qe;
        qw_jb2_mq_renorm(mq);
        return context->mps;
    }
    {
        int decision = 1 - context->mps;
        if (state->switch_mps) {
            context->mps = (uint8_t)decision;
        }
        context->index = state->nlps;
        mq->a = qe;
        qw_jb2_mq_renorm(mq);
        return decision;
    }
}

typedef struct {
    uint8_t *out;
    size_t capacity;
    size_t size;
    uint32_t c;
    uint16_t a;
    int ct;
    uint8_t last;
    int overflow;
} QwJb2MqEncoder;

static void qw_jb2_mq_byteout(QwJb2MqEncoder *mq) {
    if (mq->size + 1u >= mq->capacity) {
        mq->overflow = 1;
        return;
    }
    if (mq->last == 0xFFu) {
        mq->out[mq->size++] = (uint8_t)(mq->c >> 20);
        mq->c &= 0xFFFFFu;
        mq->ct = 7;
    } else if (mq->c < 0x8000000u) {
        mq->out[mq->size++] = (uint8_t)(mq->c >> 19);
        mq->c &= 0x7FFFFu;
        mq->ct = 8;
    } else {
        mq->out[mq->size - 1u]++;
        if (mq->out[mq->size - 1u] == 0xFFu) {
            mq->c &= 0x7FFFFFFu;
            mq->out[mq->size++] = (uint8_t)(mq->c >> 20);
            mq->c &= 0xFFFFFu;
            mq->ct = 7;
        } else {
            mq->out[mq->size++] = (uint8_t)(mq->c >> 19);
            mq->c &= 0x7FFFFu;
            mq->ct = 8;
        }
    }
    mq->last = mq->out[mq->size - 1u];
}

static void qw_jb2_mq_renorm_enc(QwJb2MqEncoder *mq) {
    do {
        mq->a = (uint16_t)(mq->a << 1);
        mq->c <<= 1;
        mq->ct--;
        if (mq->ct == 0) {
            qw_jb2_mq_byteout(mq);
        }
    } while ((mq->a & 0x8000u) == 0u);
}

static void qw_jb2_mq_encode(QwJb2MqEncoder *mq, QwJb2Context *context,
                             int decision) {
    const QwJb2State *state = &qw_jb2_states[context->index];
    uint16_t qe = state->qe;
    mq->a = (uint16_t)(mq->a - qe);
    if (decision == context->mps) {
        if ((mq->a & 0x8000u) != 0u) {
            mq->c += qe;
        } else {
            if (mq->a < qe) {
                mq->a = qe;
            } else {
                mq->c += qe;
            }
            context->index = state->nmps;
            qw_jb2_mq_renorm_enc(mq);
        }
    } else {
        if (mq->a < qe) {
            mq->c += qe;
        } else {
            mq->a = qe;
        }
        if (state->switch_mps) {
            context->mps ^= 1u;
        }
        context->index = state->nlps;
        qw_jb2_mq_renorm_enc(mq);
    }
}

static int qw_jb2_mq_flush(QwJb2MqEncoder *mq) {
    uint32_t temp = mq->c + mq->a;
    mq->c |= 0xFFFFu;
    if (mq->c >= temp) {
        mq->c -= 0x8000u;
    }
    mq->c <<= mq->ct;
    qw_jb2_mq_byteout(mq);
    mq->c <<= mq->ct;
    qw_jb2_mq_byteout(mq);
    if (mq->overflow) {
        return 0;
    }
    if (mq->last != 0xFFu) {
        if (mq->size + 1u >= mq->capacity) {
            return 0;
        }
        mq->out[mq->size++] = 0xFFu;
    }
    if (mq->size + 1u > mq->capacity) {
        return 0;
    }
    mq->out[mq->size++] = 0xACu;
    return 1;
}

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

static int qw_jb2_decode_generic_mq(QwJb2MqDecoder *mq,
                                     QwJb2Context *contexts, uint32_t width,
                                     uint32_t height, uint8_t *out,
                                     size_t stride, int template_id,
                                     const int atx[4], const int aty[4],
                                     int tpgdon) {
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

static int qw_jb2_decode_generic(const uint8_t *data, size_t size,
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

static int qw_jb2_encode_generic(const uint8_t *bits, size_t stride,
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

/* -------------------------------------------------------------- byte utils */

static uint32_t qw_jb2_u32(const uint8_t *data, size_t size, size_t offset) {
    if (offset + 4u > size) {
        return 0u;
    }
    return ((uint32_t)data[offset] << 24) | ((uint32_t)data[offset + 1u] << 16) |
           ((uint32_t)data[offset + 2u] << 8) | (uint32_t)data[offset + 3u];
}

static void qw_jb2_put_u32(uint8_t *data, uint32_t value) {
    data[0] = (uint8_t)(value >> 24);
    data[1] = (uint8_t)(value >> 16);
    data[2] = (uint8_t)(value >> 8);
    data[3] = (uint8_t)value;
}

#include "jbig2_huffman_inc.h"
#include "jbig2_symbols_inc.h"
#include "jbig2_refine_inc.h"
#include "jbig2_text_inc.h"

/* ------------------------------------------------------------ segment I/O */

typedef struct {
    uint32_t number;
    uint8_t type;
    uint32_t page;
    const uint8_t *data;
    size_t length;
    size_t next;
    uint32_t referred[8];
    size_t referred_count;
} QwJb2Segment;

static int qw_jb2_read_segment(const uint8_t *data, size_t size, size_t offset,
                               QwJb2Segment *segment) {
    uint8_t flags;
    size_t pos = offset;
    uint32_t referred = 0;
    uint32_t numbers_width;
    size_t retention_bytes;
    uint32_t i;
    if (pos + 6u > size) {
        return 0;
    }
    segment->number = qw_jb2_u32(data, size, pos);
    pos += 4u;
    flags = data[pos++];
    segment->type = flags & 0x3Fu;
    /* Referred-to segment count and retention flags. */
    {
        uint8_t first = data[pos];
        if ((first & 0xE0u) == 0xE0u) {
            uint32_t value = qw_jb2_u32(data, size, pos);
            referred = value & 0x1FFFFFFFu;
            pos += 4u;
            retention_bytes = (referred + 1u + 7u) / 8u;
        } else {
            referred = first >> 5;
            pos += 1u;
            retention_bytes = 0u;
        }
        if (pos + retention_bytes > size) {
            return 0;
        }
        pos += retention_bytes;
    }
    numbers_width = segment->number <= 256u ? 1u
                    : segment->number <= 65536u ? 2u
                                                : 4u;
    segment->referred_count = 0u;
    for (i = 0; i < referred; i++) {
        if (pos + numbers_width > size) {
            return 0;
        }
        if (segment->referred_count < 8u) {
            uint32_t number = 0u;
            size_t byte_index;
            for (byte_index = 0; byte_index < numbers_width; byte_index++) {
                number = (number << 8) | data[pos + byte_index];
            }
            segment->referred[segment->referred_count++] = number;
        }
        pos += numbers_width;
    }
    if ((flags & 0x40u) != 0u) {
        if (pos + 4u > size) {
            return 0;
        }
        segment->page = qw_jb2_u32(data, size, pos);
        pos += 4u;
    } else {
        if (pos + 1u > size) {
            return 0;
        }
        segment->page = data[pos++];
    }
    segment->length = qw_jb2_u32(data, size, pos);
    pos += 4u;
    if (segment->length == 0xFFFFFFFFu) {
        /* Unknown length: the data extends to the end of the stream. */
        segment->length = size - pos;
        segment->data = data + pos;
        segment->next = size;
        return 1;
    }
    if (segment->length > size - pos) {
        return 0;
    }
    segment->data = data + pos;
    segment->next = pos + segment->length;
    return 1;
}

static size_t qw_jb2_write_segment_header(uint8_t *out, uint32_t number,
                                          uint8_t type, uint32_t page,
                                          size_t length) {
    size_t pos = 0u;
    qw_jb2_put_u32(out + pos, number);
    pos += 4u;
    out[pos++] = (uint8_t)(type & 0x3Fu); /* 1-byte page association */
    out[pos++] = 0u;                      /* no referred-to segments */
    out[pos++] = (uint8_t)page;
    qw_jb2_put_u32(out + pos, (uint32_t)length);
    pos += 4u;
    return pos;
}

/* ------------------------------------------------------------------ public */

uint32_t qwjbig2_abi_version(void) {
    return QUIREWISE_JBIG2_ABI_VERSION;
}

size_t qwjbig2_row_bytes(uint32_t width) {
    return qwjbig2_mmr_row_bytes(width);
}

/* Defined below; declared here so the probe can normalise random-access
 * files before walking segments. */
static int qw_jb2_reorder_random(const uint8_t *data, size_t size,
                                 uint8_t **out, size_t *out_size);

static int qw_probe_sequential(const uint8_t *data, size_t size, size_t offset,
                               uint32_t *width, uint32_t *height);

static int qwjbig2_probe_impl(const uint8_t *data, size_t size, uint32_t *width,
                  uint32_t *height){
    if (data == NULL || size == 0u) {
        return 0;
    }
    /* Tolerate the 8-byte JBIG2 file header followed by the flags byte. */
    if (size >= 13u && memcmp(data, "\x97JB2\r\n\x1a\n", 8u) == 0) {
        if ((data[8] & 1u) == 0u) {
            uint8_t *sequential = NULL;
            size_t sequential_size = 0u;
            int ok;
            if (!qw_jb2_reorder_random(data, size, &sequential,
                                       &sequential_size)) {
                return 0;
            }
            ok = qw_probe_sequential(sequential, sequential_size, 0u, width,
                                     height);
            free(sequential);
            return ok;
        }
        /* 8-byte identifier, 1-byte flags and 4-byte page count. */
        return qw_probe_sequential(data, size, 13u, width, height);
    }
    return qw_probe_sequential(data, size, 0u, width, height);
}
QwStatus qwjbig2_probe(const uint8_t *data, size_t size, uint32_t *width,
                  uint32_t *height) {
    return qwjbig2_probe_impl(data, size, width, height)
               ? QW_STATUS_OK
               : QW_STATUS_ERR_FORMAT;
}


static int qw_probe_sequential(const uint8_t *data, size_t size, size_t offset,
                               uint32_t *width, uint32_t *height) {
    while (offset + 6u <= size) {
        QwJb2Segment segment;
        if (!qw_jb2_read_segment(data, size, offset, &segment)) {
            return 0;
        }
        if (segment.type == 48u) {
            uint32_t page_width;
            uint32_t page_height;
            uint8_t flags;
            if (segment.length < 19u) {
                return 0;
            }
            page_width = qw_jb2_u32(segment.data, segment.length, 0u);
            page_height = qw_jb2_u32(segment.data, segment.length, 4u);
            flags = segment.data[16];
            if ((flags & 0x02u) != 0u) {
                uint32_t striping =
                    ((uint32_t)segment.data[17] << 8) | segment.data[18];
                page_height = striping & 0x7FFFu;
            }
            if (page_width == 0u || page_height == 0u ||
                page_width > 0x7FFFFFFFu || page_height > 0x7FFFFFFFu) {
                return 0;
            }
            if (width != NULL) {
                *width = page_width;
            }
            if (height != NULL) {
                *height = page_height;
            }
            return 1;
        }
        if (segment.next <= offset) {
            return 0;
        }
        offset = segment.next;
    }
    return 0;
}

size_t qwjbig2_encode_bound(uint32_t width, uint32_t height) {
    size_t pixels = (size_t)width * (size_t)height;
    return (pixels / 8u) * 3u + (pixels / 8u) / 2u + 8192u;
}

static int qwjbig2_encode_impl(const uint8_t *bits, size_t bits_size, uint32_t width,
                        uint32_t height, uint8_t *out, size_t out_capacity,
                        size_t *out_size){
    size_t stride;
    size_t pos = 0u;
    size_t mq_size = 0u;
    size_t mq_capacity;
    size_t data_size;
    uint8_t *mq_data;
    uint8_t page_info[19];
    if (bits == NULL || out == NULL || out_size == NULL) {
        return 0;
    }
    if (width == 0u || height == 0u || width > 0x7FFFFFFFu ||
        height > 0x7FFFFFFFu) {
        return 0;
    }
    stride = ((size_t)width + 7u) / 8u;
    if (bits_size < stride * height) {
        return 0;
    }
    mq_capacity = qwjbig2_encode_bound(width, height);
    mq_data = (uint8_t *)malloc(mq_capacity);
    if (mq_data == NULL) {
        return 0;
    }
    if (!qw_jb2_encode_generic(bits, stride, width, height, mq_data,
                               mq_capacity, &mq_size)) {
        free(mq_data);
        return 0;
    }
    if (pos + 22u + 19u + 37u + mq_size + 22u > out_capacity) {
        free(mq_data);
        return 0;
    }
    /* Page information segment (type 48). */
    memset(page_info, 0, sizeof(page_info));
    qw_jb2_put_u32(page_info, width);
    qw_jb2_put_u32(page_info + 4u, height);
    /* X/Y resolution 0, flags: lossless = 1, default pixel 0, op OR. */
    page_info[16] = 0x01u;
    data_size = sizeof(page_info);
    pos += qw_jb2_write_segment_header(out + pos, 0u, 48u, 1u, data_size);
    memcpy(out + pos, page_info, sizeof(page_info));
    pos += sizeof(page_info);

    /* Immediate generic region segment (type 38). */
    data_size = 17u + 1u + 16u + mq_size;
    pos += qw_jb2_write_segment_header(out + pos, 1u, 38u, 1u, data_size);
    qw_jb2_put_u32(out + pos, width);
    qw_jb2_put_u32(out + pos + 4u, height);
    qw_jb2_put_u32(out + pos + 8u, 0u);
    qw_jb2_put_u32(out + pos + 12u, 0u);
    out[pos + 16u] = 0u; /* external combination operator: OR */
    pos += 17u;
    out[pos++] = 0u; /* MMR = 0, GBTEMPLATE = 0, TPGDON = 0 */
    out[pos++] = 3u;
    out[pos++] = (uint8_t)(int8_t)-1;
    out[pos++] = (uint8_t)(int8_t)-3;
    out[pos++] = (uint8_t)(int8_t)-1;
    out[pos++] = 2u;
    out[pos++] = (uint8_t)(int8_t)-2;
    out[pos++] = (uint8_t)(int8_t)-2;
    out[pos++] = (uint8_t)(int8_t)-2;
    memcpy(out + pos, mq_data, mq_size);
    pos += mq_size;
    free(mq_data);

    /* End of page (49) and end of file (51). */
    pos += qw_jb2_write_segment_header(out + pos, 2u, 49u, 1u, 0u);
    pos += qw_jb2_write_segment_header(out + pos, 3u, 51u, 0u, 0u);
    *out_size = pos;
    return 1;
}
QwStatus qwjbig2_encode(const uint8_t *bits, size_t bits_size, uint32_t width,
                        uint32_t height, uint8_t *out, size_t out_capacity,
                        size_t *out_size) {
    return qwjbig2_encode_impl(bits, bits_size, width, height, out, out_capacity, out_size)
               ? QW_STATUS_OK
               : QW_STATUS_ERR_FORMAT;
}


/* Grow a striped page whose height was declared unknown. */
static int qw_jb2_page_reserve(uint8_t **page, size_t stride, uint32_t *height,
                               uint32_t need, size_t capacity, uint8_t fill,
                               int allow_grow) {
    uint8_t *grown;
    if (need <= *height) {
        return 1;
    }
    if (!allow_grow || need > (1u << 27) ||
        stride > SIZE_MAX / (size_t)need || stride * need > capacity) {
        return 0;
    }
    grown = (uint8_t *)realloc(*page, stride * need);
    if (grown == NULL) {
        return 0;
    }
    memset(grown + (size_t)(*height) * stride, fill,
           (size_t)(need - *height) * stride);
    *page = grown;
    *height = need;
    return 1;
}

typedef struct {
    uint32_t segment;
    QwJb2Bitmap bitmap;
    uint32_t x;
    uint32_t y;
    int external;
    int used;
} QwJb2Aux;

static void qw_jb2_aux_free(QwJb2Aux *aux, size_t count) {
    size_t i;
    for (i = 0u; i < count; i++) {
        qw_jb2_bitmap_free(&aux[i].bitmap);
    }
}

typedef struct {
    uint32_t segment;
    uint32_t count;
    uint32_t width;
    uint32_t height;
    QwJb2Bitmap *patterns;
} QwJb2PatternDict;

static void qw_jb2_pattern_dict_free(QwJb2PatternDict *dict) {
    uint32_t i;
    if (dict->patterns == NULL) {
        return;
    }
    for (i = 0u; i < dict->count; i++) {
        qw_jb2_bitmap_free(&dict->patterns[i]);
    }
    free(dict->patterns);
    dict->patterns = NULL;
}

static void qw_jb2_pattern_dicts_free(QwJb2PatternDict *dicts, size_t count) {
    size_t i;
    for (i = 0u; i < count; i++) {
        qw_jb2_pattern_dict_free(&dicts[i]);
    }
    free(dicts);
}

typedef struct {
    size_t header_offset;
    size_t header_length;
    uint32_t data_length;
} QwJb2RawSegment;

static uint32_t qw_jb2_be32(const uint8_t *data) {
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
           ((uint32_t)data[2] << 8) | (uint32_t)data[3];
}

/* Reorder a random-access .jb2 file (headers first, then bodies) into the
 * sequential layout understood by the main decoder. */
static int qw_jb2_reorder_random(const uint8_t *data, size_t size,
                                 uint8_t **out, size_t *out_size) {
    QwJb2RawSegment *segments = NULL;
    size_t count = 0u;
    size_t capacity = 0u;
    size_t pos = 13u;
    size_t body_pos;
    size_t total = 0u;
    uint8_t *result;
    size_t i;

    for (;;) {
        size_t header_start = pos;
        uint8_t flags;
        size_t referred;
        size_t number_width;
        size_t page_width;
        uint32_t length;
        int type;
        if (pos + 6u > size) {
            free(segments);
            return 0;
        }
        pos += 4u; /* segment number */
        flags = data[pos++];
        type = flags & 0x3F;
        {
            uint8_t first = data[pos++];
            if ((first & 0xE0u) == 0xE0u) {
                if (pos + 3u > size) {
                    free(segments);
                    return 0;
                }
                /* The long form stores 29 bits in 4 bytes. */
                referred = (((uint32_t)first & 0x1Fu) << 24) |
                           ((uint32_t)data[pos] << 16) |
                           ((uint32_t)data[pos + 1u] << 8) |
                           (uint32_t)data[pos + 2u];
                pos += 3u;
            } else {
                referred = first >> 5;
            }
        }
        if (referred > 1048576u) {
            free(segments);
            return 0;
        }
        /* Referred-to segment numbers use 1/2/4 bytes depending on the
         * current segment number; all files in the corpus have small
         * numbers, so use the same width rule as the sequential parser. */
        {
            uint32_t number = qw_jb2_be32(data + header_start);
            number_width = number <= 256u ? 1u
                           : number <= 65536u ? 2u : 4u;
        }
        if (pos + referred * number_width > size) {
            free(segments);
            return 0;
        }
        pos += referred * number_width;
        page_width = (flags & 0x40u) ? 4u : 1u;
        if (pos + page_width + 4u > size) {
            free(segments);
            return 0;
        }
        pos += page_width;
        length = qw_jb2_be32(data + pos);
        pos += 4u;
        if (count == capacity) {
            size_t grown = capacity ? capacity * 2u : 16u;
            QwJb2RawSegment *next = (QwJb2RawSegment *)realloc(
                segments, grown * sizeof(QwJb2RawSegment));
            if (next == NULL) {
                free(segments);
                return 0;
            }
            segments = next;
            capacity = grown;
        }
        segments[count].header_offset = header_start;
        segments[count].header_length = pos - header_start;
        segments[count].data_length = length;
        count++;
        if (type == 51) {
            break;
        }
        if (count > 1048576u) {
            free(segments);
            return 0;
        }
    }
    body_pos = pos;
    for (i = 0u; i < count; i++) {
        if (segments[i].header_length > SIZE_MAX - total ||
            segments[i].data_length > SIZE_MAX - total -
                segments[i].header_length) {
            free(segments);
            return 0;
        }
        total += segments[i].header_length + segments[i].data_length;
    }
    result = (uint8_t *)malloc(total ? total : 1u);
    if (result == NULL) {
        free(segments);
        return 0;
    }
    total = 0u;
    for (i = 0u; i < count; i++) {
        if (body_pos + segments[i].data_length > size) {
            free(result);
            free(segments);
            return 0;
        }
        memcpy(result + total, data + segments[i].header_offset,
               segments[i].header_length);
        total += segments[i].header_length;
        if (segments[i].data_length) {
            memcpy(result + total, data + body_pos,
                   segments[i].data_length);
        }
        total += segments[i].data_length;
        body_pos += segments[i].data_length;
    }
    free(segments);
    *out = result;
    *out_size = total;
    return 1;
}

static int qwjbig2_decode_impl(const uint8_t *data, size_t size, uint32_t width,
                        uint32_t height, uint8_t *out, size_t out_capacity,
                        uint32_t *out_width, uint32_t *out_height){
    size_t offset = 0u;
    uint8_t *page = NULL;
    size_t stride = 0u;
    uint32_t page_width = 0u;
    uint32_t page_height = 0u;
    int page_height_known = 1;
    uint32_t final_height = 0u;
    uint8_t default_pixel = 0u;
    int saw_page_info = 0;
    int status = 0;
    QwJb2SymbolSet *sets = NULL;
    size_t set_count = 0u;
    QwJb2Aux *aux = NULL;
    size_t aux_count = 0u;
    QwJb2PatternDict *patterns = NULL;
    size_t pattern_count = 0u;
    if (data == NULL || size == 0u || out == NULL) {
        return 0;
    }
    /* Some producers prepend the 8-byte JBIG2 file header to an embedded
     * stream; 7.2 allows the embedded organisation, and readers are expected
     * to tolerate the header. */
    if (size >= 13u && memcmp(data, "\x97JB2\r\n\x1a\n", 8u) == 0) {
        if ((data[8] & 1u) == 0u) {
            uint8_t *sequential = NULL;
            size_t sequential_size = 0u;
            int ok;
            if (!qw_jb2_reorder_random(data, size, &sequential,
                                       &sequential_size)) {
                return 0;
            }
            ok = qwjbig2_decode_impl(sequential, sequential_size, width,
                                     height, out, out_capacity, out_width,
                                     out_height);
            free(sequential);
            return ok;
        }
        /* 8-byte identifier, 1-byte flags and 4-byte page count. */
        data += 13u;
        size -= 13u;
    }
    while (offset + 6u <= size) {
        QwJb2Segment segment;
        if (!qw_jb2_read_segment(data, size, offset, &segment)) {
            break;
        }
        offset = segment.next;
        if (segment.type == 0u) {
            QwJb2SymbolSet set;
            QwJb2Bitmap *imports = NULL;
            size_t import_count = 0u;
            const QwJb2Context *inherited = NULL;
            const QwJb2Context *inherited_gr = NULL;
            size_t ref_index;
            for (ref_index = 0u; ref_index < segment.referred_count;
                 ref_index++) {
                size_t s;
                for (s = 0u; s < set_count; s++) {
                    if (sets[s].segment == segment.referred[ref_index]) {
                        import_count += sets[s].count;
                        if (sets[s].gb_contexts != NULL) {
                            inherited = sets[s].gb_contexts;
                        }
                        if (sets[s].gr_contexts != NULL) {
                            inherited_gr = sets[s].gr_contexts;
                        }
                        break;
                    }
                }
            }
            if (import_count != 0u) {
                size_t filled = 0u;
                imports = (QwJb2Bitmap *)calloc(import_count,
                                                sizeof(QwJb2Bitmap));
                if (imports == NULL) {
                    goto done;
                }
                for (ref_index = 0u; ref_index < segment.referred_count;
                     ref_index++) {
                    size_t s;
                    for (s = 0u; s < set_count; s++) {
                        if (sets[s].segment == segment.referred[ref_index]) {
                            size_t k;
                            for (k = 0u; k < sets[s].count; k++) {
                                imports[filled++] = sets[s].symbols[k];
                            }
                            break;
                        }
                    }
                }
                import_count = filled;
            }
            if (!qw_jb2_decode_symbol_dict(segment.data, segment.length,
                                           segment.number, imports,
                                           import_count, inherited,
                                           inherited_gr, &set)) {
                free(imports);
                goto done;
            }
            free(imports);
#ifdef QW_JB2_DEBUG
            fprintf(stderr, "stored symbol set seg=%u symbols=%zu\n",
                    set.segment, set.count);
#endif
            {
                QwJb2SymbolSet *grown = (QwJb2SymbolSet *)realloc(
                    sets, (set_count + 1u) * sizeof(QwJb2SymbolSet));
                if (grown == NULL) {
                    qw_jb2_symbol_set_free(&set);
                    goto done;
                }
                sets = grown;
                sets[set_count++] = set;
            }
            continue;
        }
        if (segment.type == 16u) {
            const uint8_t *payload = segment.data;
            size_t payload_size = segment.length;
            uint32_t hdpw;
            uint32_t hdph;
            uint32_t graymax;
            uint32_t count;
            int hdmmr;
            int hdtemplate;
            int atx[4];
            int aty[4];
            QwJb2Bitmap collective;
            QwJb2PatternDict *grown;
            if (payload_size < 7u) {
                goto done;
            }
            hdmmr = payload[0] & 1;
            hdtemplate = (payload[0] >> 1) & 3;
            hdpw = payload[1];
            hdph = payload[2];
            graymax = qw_jb2_u32(payload, payload_size, 3u);
            if (hdmmr && hdtemplate != 0) {
                goto done;
            }
            if (hdpw == 0u || hdph == 0u || graymax >= 4095u) {
                goto done;
            }
            count = graymax + 1u;
            if (count > 4096u || hdpw > 1048576u / count ||
                hdpw * count > 1048576u) {
                goto done;
            }
            memset(&collective, 0, sizeof(collective));
            if (!qw_jb2_bitmap_alloc(&collective, hdpw * count, hdph)) {
                goto done;
            }
            atx[0] = -(int)hdpw;
            aty[0] = 0;
            atx[1] = -3;
            aty[1] = -1;
            atx[2] = 2;
            aty[2] = -2;
            atx[3] = -2;
            aty[3] = -2;
            if (!qw_jb2_decode_generic(payload + 7u, payload_size - 7u,
                                       hdpw * count, hdph, collective.bits,
                                       collective.stride, hdmmr, hdtemplate,
                                       atx, aty, 0)) {
                qw_jb2_bitmap_free(&collective);
                goto done;
            }
            grown = (QwJb2PatternDict *)realloc(
                patterns, (pattern_count + 1u) * sizeof(QwJb2PatternDict));
            if (grown == NULL) {
                qw_jb2_bitmap_free(&collective);
                goto done;
            }
            patterns = grown;
            memset(&patterns[pattern_count], 0, sizeof(patterns[pattern_count]));
            patterns[pattern_count].segment = segment.number;
            patterns[pattern_count].count = count;
            patterns[pattern_count].width = hdpw;
            patterns[pattern_count].height = hdph;
            patterns[pattern_count].patterns = (QwJb2Bitmap *)calloc(
                count, sizeof(QwJb2Bitmap));
            if (patterns[pattern_count].patterns == NULL) {
                qw_jb2_bitmap_free(&collective);
                goto done;
            }
            {
                uint32_t i;
                int ok = 1;
                for (i = 0u; i < count; i++) {
                    uint32_t row;
                    QwJb2Bitmap *pat = &patterns[pattern_count].patterns[i];
                    if (!qw_jb2_bitmap_alloc(pat, hdpw, hdph)) {
                        ok = 0;
                        break;
                    }
                    for (row = 0u; row < hdph; row++) {
                        uint32_t column;
                        for (column = 0u; column < hdpw; column++) {
                            if (qw_jb2_pixel(&collective,
                                             (long)(i * hdpw + column),
                                             (long)row)) {
                                pat->bits[(size_t)row * pat->stride +
                                          column / 8u] |=
                                    (uint8_t)(0x80u >> (column & 7u));
                            }
                        }
                    }
                }
                qw_jb2_bitmap_free(&collective);
                if (!ok) {
                    goto done;
                }
            }
            pattern_count++;
            continue;
        }
        if (segment.type == 20u || segment.type == 22u ||
            segment.type == 23u) {
            const uint8_t *payload = segment.data;
            size_t payload_size = segment.length;
            uint32_t rw;
            uint32_t rh;
            uint32_t rx;
            uint32_t ry;
            int external;
            int halftone_flags;
            int hmmr;
            int htemplate;
            int henableskip;
            int hcombop;
            int hdefpixel;
            uint32_t hgw;
            uint32_t hgh;
            int32_t hgx;
            int32_t hgy;
            uint32_t hrx;
            uint32_t hry;
            QwJb2PatternDict *dict = NULL;
            size_t dict_index;
            uint32_t hbpp = 1u;
            QwJb2Bitmap *planes = NULL;
            QwJb2Context *gray_contexts = NULL;
            QwJb2MqDecoder gray_mq;
            QwJb2Bitmap halftone;
            int atx[4] = {3, -3, 2, -2};
            int aty[4] = {-1, -1, -2, -2};
            if (!saw_page_info || payload_size < 38u) {
                goto done;
            }
            rw = qw_jb2_u32(payload, payload_size, 0u);
            rh = qw_jb2_u32(payload, payload_size, 4u);
            rx = qw_jb2_u32(payload, payload_size, 8u);
            ry = qw_jb2_u32(payload, payload_size, 12u);
            external = payload[16] & 0x07u;
            halftone_flags = payload[17];
            hmmr = halftone_flags & 1;
            htemplate = (halftone_flags >> 1) & 3;
            henableskip = (halftone_flags >> 3) & 1;
            hcombop = (halftone_flags >> 4) & 7;
            hdefpixel = (halftone_flags >> 7) & 1;
            hgw = qw_jb2_u32(payload, payload_size, 18u);
            hgh = qw_jb2_u32(payload, payload_size, 22u);
            hgx = (int32_t)qw_jb2_u32(payload, payload_size, 26u);
            hgy = (int32_t)qw_jb2_u32(payload, payload_size, 30u);
            hrx = (uint32_t)(((uint32_t)payload[34] << 8) | payload[35]);
            hry = (uint32_t)(((uint32_t)payload[36] << 8) | payload[37]);
            if (hmmr || henableskip) {
                goto done;
            }
            if (rw == 0u || rh == 0u || rw > 1048576u || rh > 1048576u ||
                rx >= page_width || ry > 0x7FFFFFFFu - rh) {
                goto done;
            }
            if (hgw == 0u || hgh == 0u || hgw > 1048576u ||
                hgh > 1048576u) {
                goto done;
            }
            for (dict_index = 0u; dict_index < pattern_count; dict_index++) {
                size_t ref;
                for (ref = 0u; ref < segment.referred_count; ref++) {
                    if (patterns[dict_index].segment == segment.referred[ref]) {
                        dict = &patterns[dict_index];
                        break;
                    }
                }
                if (dict != NULL) {
                    break;
                }
            }
            if (dict == NULL || dict->count == 0u) {
                goto done;
            }
            while (dict->count > (1u << hbpp) && hbpp < 16u) {
                hbpp++;
            }
            planes = (QwJb2Bitmap *)calloc(hbpp, sizeof(QwJb2Bitmap));
            gray_contexts = (QwJb2Context *)calloc(QW_JB2_MAX_CONTEXTS,
                                                   sizeof(QwJb2Context));
            if (planes == NULL || gray_contexts == NULL) {
                free(planes);
                free(gray_contexts);
                goto done;
            }
            {
                uint32_t plane;
                int ok = 1;
                for (plane = 0u; plane < hbpp; plane++) {
                    if (!qw_jb2_bitmap_alloc(&planes[plane], hgw, hgh)) {
                        ok = 0;
                        break;
                    }
                }
                if (!ok) {
                    for (plane = 0u; plane < hbpp; plane++) {
                        qw_jb2_bitmap_free(&planes[plane]);
                    }
                    free(planes);
                    free(gray_contexts);
                    goto done;
                }
            }
            qw_jb2_mq_init(&gray_mq, payload + 38u, payload_size - 38u);
            {
                int plane;
                int ok = 1;
                for (plane = (int)hbpp - 1; plane >= 0; plane--) {
                    if (!qw_jb2_decode_generic_mq(
                            &gray_mq, gray_contexts, hgw, hgh,
                            planes[plane].bits, planes[plane].stride,
                            htemplate, atx, aty, 0)) {
                        ok = 0;
                        break;
                    }
                    if ((uint32_t)plane < hbpp - 1u) {
                        QwJb2Bitmap *higher = &planes[plane + 1u];
                        size_t k;
                        for (k = 0u; k < planes[plane].stride * hgh; k++) {
                            planes[plane].bits[k] ^= higher->bits[k];
                        }
                    }
                }
                if (!ok) {
                    uint32_t plane2;
                    for (plane2 = 0u; plane2 < hbpp; plane2++) {
                        qw_jb2_bitmap_free(&planes[plane2]);
                    }
                    free(planes);
                    free(gray_contexts);
                    goto done;
                }
            }
            free(gray_contexts);
            memset(&halftone, 0, sizeof(halftone));
            if (!qw_jb2_bitmap_alloc(&halftone, rw, rh)) {
                uint32_t plane2;
                for (plane2 = 0u; plane2 < hbpp; plane2++) {
                    qw_jb2_bitmap_free(&planes[plane2]);
                }
                free(planes);
                goto done;
            }
            if (hdefpixel) {
                memset(halftone.bits, 0xFF, halftone.stride * rh);
            }
            {
                uint32_t mg;
                for (mg = 0u; mg < hgh; mg++) {
                    uint32_t ng;
                    for (ng = 0u; ng < hgw; ng++) {
                        int64_t gx = ((int64_t)hgx +
                                      (int64_t)mg * (int64_t)hry +
                                      (int64_t)ng * (int64_t)hrx) >> 8;
                        int64_t gy = ((int64_t)hgy +
                                      (int64_t)mg * (int64_t)hrx -
                                      (int64_t)ng * (int64_t)hry) >> 8;
                        uint32_t gray = 0u;
                        uint32_t plane;
                        for (plane = 0u; plane < hbpp; plane++) {
                            gray |= (uint32_t)qw_jb2_pixel(
                                        &planes[plane], (long)ng, (long)mg)
                                    << plane;
                        }
                        if (gray >= dict->count) {
                            gray = dict->count - 1u;
                        }
                        qw_jb2_combine_bits(halftone.bits, halftone.stride,
                                            rw, rh, &dict->patterns[gray],
                                            (int)gx, (int)gy,
                                            hcombop > 4 ? 4 : hcombop);
                    }
                }
            }
            {
                uint32_t plane2;
                for (plane2 = 0u; plane2 < hbpp; plane2++) {
                    qw_jb2_bitmap_free(&planes[plane2]);
                }
            }
            free(planes);
            if (!page_height_known &&
                !qw_jb2_page_reserve(&page, stride, &page_height, ry + rh,
                                     out_capacity, default_pixel, 1)) {
                qw_jb2_bitmap_free(&halftone);
                goto done;
            }
            qw_jb2_combine_bits(page, stride, page_width, page_height,
                                &halftone, (int)rx, (int)ry, external);
            qw_jb2_bitmap_free(&halftone);
            continue;
        }
        if (segment.type == 4u || segment.type == 6u || segment.type == 7u) {
            QwJb2Bitmap *symbols = NULL;
#ifdef QW_JB2_DEBUG
            fprintf(stderr, "text seg=%u refs=%zu\n", segment.number,
                    segment.referred_count);
#endif
            size_t symbol_count = 0u;
            size_t index;
            QwJb2Bitmap region;
            if (!saw_page_info) {
                goto done;
            }
            for (index = 0u; index < segment.referred_count; index++) {
                size_t s;
                for (s = 0u; s < set_count; s++) {
                    if (sets[s].segment == segment.referred[index]) {
                        symbol_count += sets[s].count;
                        break;
                    }
                }
            }
            if (symbol_count == 0u && set_count > 0u) {
                symbol_count = sets[set_count - 1u].count;
            }
            symbols = (QwJb2Bitmap *)calloc(symbol_count != 0u ? symbol_count
                                                              : 1u,
                                            sizeof(QwJb2Bitmap));
            if (symbols == NULL) {
                goto done;
            }
            symbol_count = 0u;
            for (index = 0u; index < segment.referred_count; index++) {
                size_t s;
                for (s = 0u; s < set_count; s++) {
                    if (sets[s].segment == segment.referred[index]) {
                        size_t k;
                        for (k = 0u; k < sets[s].count; k++) {
                            symbols[symbol_count++] = sets[s].symbols[k];
                        }
                        break;
                    }
                }
            }
            if (symbol_count == 0u) {
                size_t k;
                QwJb2SymbolSet *last = &sets[set_count - 1u];
                for (k = 0u; k < last->count; k++) {
                    symbols[symbol_count++] = last->symbols[k];
                }
            }
            if (!qw_jb2_decode_text_region(segment.data, segment.length,
                                           symbols, symbol_count, &region)) {
                free(symbols);
                goto done;
            }
            {
                uint32_t rx = qw_jb2_u32(segment.data, segment.length, 8u);
                uint32_t ry = qw_jb2_u32(segment.data, segment.length, 12u);
                int external = segment.data[16] & 0x07;
                if (segment.type == 4u) {
                    QwJb2Aux *grown = (QwJb2Aux *)realloc(
                        aux, (aux_count + 1u) * sizeof(QwJb2Aux));
                    if (grown == NULL) {
                        qw_jb2_bitmap_free(&region);
                        free(symbols);
                        goto done;
                    }
                    aux = grown;
                    memset(&aux[aux_count], 0, sizeof(aux[aux_count]));
                    aux[aux_count].segment = segment.number;
                    aux[aux_count].bitmap = region;
                    aux[aux_count].x = rx;
                    aux[aux_count].y = ry;
                    aux[aux_count].external = external;
                    aux_count++;
                    free(symbols);
                    continue;
                }
                if (rx >= page_width || ry > 0x7FFFFFFFu - region.height ||
                    (page_height_known && ry >= page_height)) {
                    qw_jb2_bitmap_free(&region);
                    free(symbols);
                    goto done;
                }
                if (!page_height_known &&
                    !qw_jb2_page_reserve(&page, stride, &page_height,
                                         ry + region.height, out_capacity,
                                         default_pixel, 1)) {
                    qw_jb2_bitmap_free(&region);
                    free(symbols);
                    goto done;
                }
                qw_jb2_combine_bits(page, stride, page_width, page_height,
                                    &region, (int)rx, (int)ry, external);
            }
            qw_jb2_bitmap_free(&region);
            free(symbols);
            continue;
        }
        if (segment.type == 48u) {
            uint32_t w;
            uint32_t h;
            uint8_t flags;
            uint16_t striping;
            if (segment.length < 19u || saw_page_info) {
                goto done;
            }
            w = qw_jb2_u32(segment.data, segment.length, 0u);
            h = qw_jb2_u32(segment.data, segment.length, 4u);
            flags = segment.data[16];
            striping = (uint16_t)(((uint16_t)segment.data[17] << 8) |
                                  segment.data[18]);
            if (w == 0u || w > 0x7FFFFFFFu || w != width) {
                goto done;
            }
            if (h == 0xFFFFFFFFu) {
                /* Unknown height: the page must be striped and grows as end
                 * of stripe segments report their end rows. */
                if ((striping & 0x8000u) == 0u ||
                    (striping & 0x7FFFu) == 0u) {
                    goto done;
                }
                page_height_known = 0;
                final_height = 0u;
                h = (uint32_t)(striping & 0x7FFFu);
            } else {
                if (h == 0u || h > 0x7FFFFFFFu || h != height) {
                    goto done;
                }
            }
            stride = ((size_t)w + 7u) / 8u;
            if (stride > SIZE_MAX / (size_t)h || out_capacity < stride * h) {
                goto done;
            }
            page = (uint8_t *)malloc(stride * h);
            if (page == NULL) {
                goto done;
            }
            page_width = w;
            page_height = h;
            default_pixel = (flags & 0x04u) != 0u ? 0xFFu : 0x00u;
            memset(page, default_pixel ? 0xFF : 0x00, stride * h);
            saw_page_info = 1;
            continue;
        }
        if (segment.type == 40u || segment.type == 42u ||
            segment.type == 43u) {
            const uint8_t *payload = segment.data;
            size_t payload_size = segment.length;
            uint32_t rw;
            uint32_t rh;
            uint32_t rx;
            uint32_t ry;
            int external;
            int template_id;
            int tpgron;
            int at[4] = {0, 0, 0, 0};
            size_t pos = 18u;
            QwJb2Bitmap reference_view;
            const QwJb2Bitmap *reference = NULL;
            QwJb2Aux *aux_ref = NULL;
            QwJb2Bitmap refined;
            QwJb2Context *contexts;
            QwJb2MqDecoder mq;
            size_t aux_index;
            if (!saw_page_info || payload_size < 18u) {
                goto done;
            }
            rw = qw_jb2_u32(payload, payload_size, 0u);
            rh = qw_jb2_u32(payload, payload_size, 4u);
            rx = qw_jb2_u32(payload, payload_size, 8u);
            ry = qw_jb2_u32(payload, payload_size, 12u);
            external = payload[16] & 0x07u;
            template_id = payload[17] & 1u;
            tpgron = (payload[17] >> 1) & 1u;
            if (rw == 0u || rh == 0u || rw > 1048576u || rh > 1048576u ||
                rx >= page_width || ry > 0x7FFFFFFFu - rh) {
                goto done;
            }
            if (!template_id) {
                if (payload_size < 22u) {
                    goto done;
                }
                at[0] = (int8_t)payload[18];
                at[1] = (int8_t)payload[19];
                at[2] = (int8_t)payload[20];
                at[3] = (int8_t)payload[21];
                pos = 22u;
            }
            for (aux_index = 0u; aux_index < aux_count; aux_index++) {
                size_t r;
                for (r = 0u; r < segment.referred_count; r++) {
                    if (!aux[aux_index].used &&
                        aux[aux_index].segment == segment.referred[r]) {
                        aux_ref = &aux[aux_index];
                        break;
                    }
                }
                if (aux_ref != NULL) {
                    break;
                }
            }
            if (aux_ref != NULL) {
                reference = &aux_ref->bitmap;
            } else {
                reference_view.bits = page;
                reference_view.stride = stride;
                reference_view.width = page_width;
                reference_view.height = page_height;
                reference = &reference_view;
            }
            if (!qw_jb2_bitmap_alloc(&refined, rw, rh)) {
                goto done;
            }
            contexts = (QwJb2Context *)calloc(QW_JB2_REFINE_CONTEXTS,
                                              sizeof(QwJb2Context));
            if (contexts == NULL) {
                qw_jb2_bitmap_free(&refined);
                goto done;
            }
            qw_jb2_mq_init(&mq, payload + pos, payload_size - pos);
            if (!qw_jb2_decode_refinement(&mq, contexts, reference, 0, 0,
                                          template_id, at, tpgron, &refined)) {
                free(contexts);
                qw_jb2_bitmap_free(&refined);
                goto done;
            }
            free(contexts);
            if (aux_ref != NULL) {
                aux_ref->used = 1;
                qw_jb2_bitmap_free(&aux_ref->bitmap);
            }
            if (segment.type == 40u) {
                QwJb2Aux *grown = (QwJb2Aux *)realloc(
                    aux, (aux_count + 1u) * sizeof(QwJb2Aux));
                if (grown == NULL) {
                    qw_jb2_bitmap_free(&refined);
                    goto done;
                }
                aux = grown;
                memset(&aux[aux_count], 0, sizeof(aux[aux_count]));
                aux[aux_count].segment = segment.number;
                aux[aux_count].bitmap = refined;
                aux[aux_count].x = rx;
                aux[aux_count].y = ry;
                aux[aux_count].external = external;
                aux_count++;
            } else {
                if (!page_height_known &&
                    !qw_jb2_page_reserve(&page, stride, &page_height, ry + rh,
                                         out_capacity, default_pixel, 1)) {
                    qw_jb2_bitmap_free(&refined);
                    goto done;
                }
                qw_jb2_combine_bits(page, stride, page_width, page_height,
                                    &refined, (int)rx, (int)ry, external);
                qw_jb2_bitmap_free(&refined);
            }
            continue;
        }
        if (segment.type == 38u || segment.type == 39u ||
            segment.type == 36u) {
            const uint8_t *region = segment.data;
            size_t region_size = segment.length;
            uint32_t rw;
            uint32_t rh;
            uint32_t rx;
            uint32_t ry;
            uint8_t gen_flags;
            uint8_t external;
            int template_id;
            int mmr;
            int tpgdon;
            int atx[4] = {3, -3, 2, -2};
            int aty[4] = {-1, -1, -2, -2};
            uint8_t *bitmap;
            size_t region_stride;
            if (!saw_page_info || region_size < 18u) {
                goto done;
            }
            rw = qw_jb2_u32(region, region_size, 0u);
            rh = qw_jb2_u32(region, region_size, 4u);
            rx = qw_jb2_u32(region, region_size, 8u);
            ry = qw_jb2_u32(region, region_size, 12u);
            external = region[16] & 0x07u;
            gen_flags = region[17];
            mmr = (gen_flags & 0x01u) != 0u;
            template_id = (gen_flags >> 1) & 0x03;
            tpgdon = (gen_flags & 0x08u) != 0u;
            if (rw == 0u || rh == 0u || rw > 1048576u || rh > 1048576u ||
                rx >= page_width || ry > 0x7FFFFFFFu - rh ||
                (page_height_known && ry >= page_height)) {
                goto done;
            }
            if ((((size_t)rw + 7u) / 8u) > SIZE_MAX / (size_t)rh ||
                ((((size_t)rw + 7u) / 8u) * rh) > 64u * 1024u * 1024u) {
                goto done;
            }
            if (!page_height_known &&
                !qw_jb2_page_reserve(&page, stride, &page_height, ry + rh,
                                     out_capacity, default_pixel, 1)) {
                goto done;
            }
            if (!mmr) {
                size_t at_bytes = template_id == 0 ? 8u : 2u;
                size_t at;
                if (region_size < 18u + at_bytes) {
                    goto done;
                }
                at = 18u;
                if (template_id == 0) {
                    atx[0] = (int8_t)region[at + 0u];
                    aty[0] = (int8_t)region[at + 1u];
                    atx[1] = (int8_t)region[at + 2u];
                    aty[1] = (int8_t)region[at + 3u];
                    atx[2] = (int8_t)region[at + 4u];
                    aty[2] = (int8_t)region[at + 5u];
                    atx[3] = (int8_t)region[at + 6u];
                    aty[3] = (int8_t)region[at + 7u];
                } else {
                    atx[0] = (int8_t)region[at + 0u];
                    aty[0] = (int8_t)region[at + 1u];
                }
                region += 18u + at_bytes;
                region_size -= 18u + at_bytes;
            } else {
                region += 18u;
                region_size -= 18u;
            }
            region_stride = ((size_t)rw + 7u) / 8u;
            bitmap = (uint8_t *)calloc(region_stride, rh);
            if (bitmap == NULL) {
                goto done;
            }
            if (!qw_jb2_decode_generic(region, region_size, rw, rh, bitmap,
                                       region_stride, mmr, template_id, atx,
                                       aty, tpgdon)) {
                free(bitmap);
                goto done;
            }
            if (segment.type == 36u) {
                QwJb2Aux *grown = (QwJb2Aux *)realloc(
                    aux, (aux_count + 1u) * sizeof(QwJb2Aux));
                if (grown == NULL) {
                    free(bitmap);
                    goto done;
                }
                aux = grown;
                memset(&aux[aux_count], 0, sizeof(aux[aux_count]));
                aux[aux_count].segment = segment.number;
                aux[aux_count].bitmap.bits = bitmap;
                aux[aux_count].bitmap.stride = region_stride;
                aux[aux_count].bitmap.width = rw;
                aux[aux_count].bitmap.height = rh;
                aux[aux_count].x = rx;
                aux[aux_count].y = ry;
                aux[aux_count].external = external;
                aux_count++;
                continue;
            }
            {
                uint32_t row;
                for (row = 0; row < rh; row++) {
                    uint32_t col;
                    size_t page_row = (size_t)(ry + row) * stride;
                    size_t bit_row = (size_t)row * region_stride;
                    for (col = 0; col < rw; col++) {
                        size_t page_offset = page_row + (size_t)(rx + col) / 8u;
                        uint8_t bit_mask = (uint8_t)(0x80u >> ((rx + col) & 7u));
                        int bit =
                            (bitmap[bit_row + (size_t)col / 8u] >>
                             (7u - (col & 7u))) &
                            1;
                        int page_bit = (page[page_offset] & bit_mask) != 0;
                        int result;
                        switch (external) {
                        case 0:
                            result = page_bit | bit;
                            break;
                        case 1:
                            result = page_bit & bit;
                            break;
                        case 2:
                            result = page_bit ^ bit;
                            break;
                        case 3:
                            result = !(page_bit ^ bit);
                            break;
                        default:
                            result = bit;
                            break;
                        }
                        if (result) {
                            page[page_offset] |= bit_mask;
                        } else {
                            page[page_offset] &= (uint8_t)~bit_mask;
                        }
                    }
                }
            }
            free(bitmap);
            continue;
        }
        if (segment.type == 49u || segment.type == 51u) {
            continue;
        }
        if (segment.type == 50u) {
            if (!page_height_known && segment.length >= 4u) {
                uint32_t end_row = qw_jb2_u32(segment.data, segment.length, 0u);
                if (end_row != 0xFFFFFFFFu &&
                    end_row < 0x7FFFFFFFu) {
                    uint32_t need = end_row + 1u;
                    if (!qw_jb2_page_reserve(&page, stride, &page_height,
                                             need, out_capacity, default_pixel,
                                             1)) {
                        goto done;
                    }
                    if (need > final_height) {
                        final_height = need;
                    }
                }
            }
            continue;
        }
        if (segment.type == 52u) {
            continue;
        }
        if (segment.type == 62u) {
            /* Extension segments carry comments/metadata and do not affect
             * the page bitmap; the UBC conformance streams start with one. */
            continue;
        }
        /* Pattern dictionary, halftone and refinement: unsupported. */
        goto done;
    }
    if (page != NULL && saw_page_info) {
        if (!page_height_known) {
            page_height = final_height != 0u ? final_height : page_height;
            if (stride > SIZE_MAX / (size_t)page_height ||
                out_capacity < stride * page_height) {
                goto done;
            }
        }
        memcpy(out, page, stride * page_height);
        if (out_width != NULL) {
            *out_width = page_width;
        }
        if (out_height != NULL) {
            *out_height = page_height;
        }
        status = 1;
    }
done:
    {
        size_t s;
        for (s = 0u; s < set_count; s++) {
            qw_jb2_symbol_set_free(&sets[s]);
        }
        free(sets);
    }
    qw_jb2_aux_free(aux, aux_count);
    free(aux);
    qw_jb2_pattern_dicts_free(patterns, pattern_count);
    free(page);
    return status;
}
QwStatus qwjbig2_decode(const uint8_t *data, size_t size, uint32_t width,
                        uint32_t height, uint8_t *out, size_t out_capacity,
                        uint32_t *out_width, uint32_t *out_height) {
    return qwjbig2_decode_impl(data, size, width, height, out, out_capacity, out_width, out_height)
               ? QW_STATUS_OK
               : QW_STATUS_ERR_FORMAT;
}

