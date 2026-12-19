/*
 * JBIG2 public entry points: ABI/version helpers, stream probing, the
 * standalone encoder, and wrappers around the internal decoder.
 *
 * References: ITU-T Recommendation T.88 (02/2000), 7.2 segment headers and
 * 7.4.8 page information. Generic-region coding lives in jbig2_generic.c;
 * the MQ coder in jbig2_mq.c; segment I/O in jbig2_stream.c; the main page
 * decoder in jbig2_decode.c.
 */

#include "quirewise/jbig2/jbig2.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "internal/jbig2_internal.h"
#include "internal/mmr.h"

/* ------------------------------------------------------------------ public */

uint32_t qwjbig2_abi_version(void) {
    return QUIREWISE_JBIG2_ABI_VERSION;
}

size_t qwjbig2_row_bytes(uint32_t width) {
    return qwjbig2_mmr_row_bytes(width);
}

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

QwStatus qwjbig2_decode(const uint8_t *data, size_t size, uint32_t width,
                        uint32_t height, uint8_t *out, size_t out_capacity,
                        uint32_t *out_width, uint32_t *out_height) {
    return qwjbig2_decode_impl(data, size, width, height, out, out_capacity, out_width, out_height)
               ? QW_STATUS_OK
               : QW_STATUS_ERR_FORMAT;
}
