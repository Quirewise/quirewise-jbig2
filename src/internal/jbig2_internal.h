#ifndef QUIREWISE_JBIG2_INTERNAL_H
#define QUIREWISE_JBIG2_INTERNAL_H

/* Shared internal declarations for the JBIG2 translation units. This header
 * is compiled from src/internal and is not installed or exported. */

#include <stddef.h>
#include <stdint.h>

#include "quirewise/jbig2/jbig2.h"

#if defined(__GNUC__) && !defined(_WIN32)
#define QW_JB2_LOCAL __attribute__((visibility("hidden")))
#else
#define QW_JB2_LOCAL
#endif

#define QW_JB2_MAX_CONTEXTS 65536u
#define QW_JB2_ENCODE_PAD 4096u

typedef struct {
    uint16_t qe;
    uint8_t nmps;
    uint8_t nlps;
    uint8_t switch_mps;
} QwJb2State;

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

/* MQ arithmetic coder (jbig2_mq.c). */
QW_JB2_LOCAL void qw_jb2_mq_init(QwJb2MqDecoder *mq, const uint8_t *data,
                                 size_t size);
QW_JB2_LOCAL int qw_jb2_mq_decode(QwJb2MqDecoder *mq, QwJb2Context *context);
QW_JB2_LOCAL void qw_jb2_mq_encode(QwJb2MqEncoder *mq, QwJb2Context *context,
                                   int decision);
QW_JB2_LOCAL int qw_jb2_mq_flush(QwJb2MqEncoder *mq);

/* Generic regions (jbig2_generic.c). */
QW_JB2_LOCAL int qw_jb2_decode_generic_mq(
    QwJb2MqDecoder *mq, QwJb2Context *contexts, uint32_t width,
    uint32_t height, uint8_t *out, size_t stride, int template_id,
    const int atx[4], const int aty[4], int tpgdon);
QW_JB2_LOCAL int qw_jb2_decode_generic(const uint8_t *data, size_t size,
                                       uint32_t width, uint32_t height,
                                       uint8_t *out, size_t stride, int mmr,
                                       int template_id, const int atx[4],
                                       const int aty[4], int tpgdon);
QW_JB2_LOCAL int qw_jb2_encode_generic(const uint8_t *bits, size_t stride,
                                       uint32_t width, uint32_t height,
                                       uint8_t *out, size_t capacity,
                                       size_t *out_size);

/* Segment/byte stream helpers (jbig2_stream.c). */
QW_JB2_LOCAL uint32_t qw_jb2_u32(const uint8_t *data, size_t size,
                                 size_t offset);
QW_JB2_LOCAL void qw_jb2_put_u32(uint8_t *data, uint32_t value);
QW_JB2_LOCAL int qw_jb2_read_segment(const uint8_t *data, size_t size,
                                     size_t offset, QwJb2Segment *segment);
QW_JB2_LOCAL size_t qw_jb2_write_segment_header(uint8_t *out, uint32_t number,
                                                uint8_t type, uint32_t page,
                                                size_t length);
QW_JB2_LOCAL int qw_jb2_reorder_random(const uint8_t *data, size_t size,
                                       uint8_t **out, size_t *out_size);

/* Main decoder (jbig2_decode.c); called by qwjbig2_decode(). */
QW_JB2_LOCAL int qwjbig2_decode_impl(const uint8_t *data, size_t size,
                                     uint32_t width, uint32_t height,
                                     uint8_t *out, size_t out_capacity,
                                     uint32_t *out_width,
                                     uint32_t *out_height);

#endif /* QUIREWISE_JBIG2_INTERNAL_H */
