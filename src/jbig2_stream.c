/* JBIG2 stream plumbing: big-endian helpers, segment header parsing and
 * writing, and random-access-to-sequential segment reordering. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "internal/jbig2_internal.h"

/* -------------------------------------------------------------- byte utils */

QW_JB2_LOCAL uint32_t qw_jb2_u32(const uint8_t *data, size_t size, size_t offset) {
    if (offset + 4u > size) {
        return 0u;
    }
    return ((uint32_t)data[offset] << 24) | ((uint32_t)data[offset + 1u] << 16) |
           ((uint32_t)data[offset + 2u] << 8) | (uint32_t)data[offset + 3u];
}

QW_JB2_LOCAL void qw_jb2_put_u32(uint8_t *data, uint32_t value) {
    data[0] = (uint8_t)(value >> 24);
    data[1] = (uint8_t)(value >> 16);
    data[2] = (uint8_t)(value >> 8);
    data[3] = (uint8_t)value;
}

/* ------------------------------------------------------------ segment I/O */

QW_JB2_LOCAL int qw_jb2_read_segment(const uint8_t *data, size_t size, size_t offset,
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

QW_JB2_LOCAL size_t qw_jb2_write_segment_header(uint8_t *out, uint32_t number,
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
QW_JB2_LOCAL int qw_jb2_reorder_random(const uint8_t *data, size_t size,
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
