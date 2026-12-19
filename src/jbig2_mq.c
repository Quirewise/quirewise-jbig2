/* MQ arithmetic coder (ITU-T T.88 Annex E): probability states, decoder
 * registers, encoder registers and flush. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "internal/jbig2_internal.h"

/* ---------------------------------------------------------------- MQ coder */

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

QW_JB2_LOCAL void qw_jb2_mq_init(QwJb2MqDecoder *mq, const uint8_t *data,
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

QW_JB2_LOCAL int qw_jb2_mq_decode(QwJb2MqDecoder *mq, QwJb2Context *context) {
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

QW_JB2_LOCAL void qw_jb2_mq_encode(QwJb2MqEncoder *mq, QwJb2Context *context,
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

QW_JB2_LOCAL int qw_jb2_mq_flush(QwJb2MqEncoder *mq) {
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

