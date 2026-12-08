#ifndef QUIREWISE_JBIG2_H
#define QUIREWISE_JBIG2_H

/*
 * JBIG2 (ITU-T T.88) bilevel image codec, first-party implementation.
 *
 * Zero dependencies: the translation units under src/ use only the C standard
 * library, and the ITU-T T.6 (MMR) fallback needed by generic regions with
 * MMR = 1 is compiled in from src/internal/. There is no libjbig2dec, MuPDF or
 * other third-party code in the build.
 *
 * Decoder coverage (embedded and sequential streams, plus the 8-byte file
 * header and random-access reordering):
 *
 *   - page information, including striped pages of initially unknown height,
 *     the default pixel and the OR/AND/XOR/XNOR/REPLACE combination operators;
 *   - symbol dictionaries (arithmetic and Huffman), with imports from
 *     referred-to dictionaries and retained coding contexts;
 *   - text regions (arithmetic and Huffman, all four reference corners
 *     including transposed text) with refinement coding for symbol instances;
 *   - pattern dictionaries and halftone regions;
 *   - generic regions with templates 0-3, custom adaptive templates, TPGDON
 *     and MMR;
 *   - refinement regions (intermediate and immediate, with the auxiliary
 *     buffers they use);
 *   - end-of-page / end-of-stripe / end-of-file, profiles and extension
 *     segments.
 *
 * Encoder coverage: one page, one immediate generic region coded with the MQ
 * arithmetic coder (template 0). The output is a complete single-page embedded
 * stream.
 *
 * Anything outside that surface (for example streams whose segment layout this
 * implementation cannot follow) returns 0 instead of rendering garbage, so a
 * caller can substitute a placeholder.
 *
 * Bitmaps are packed one bit per pixel, most significant bit first, 1 = black
 * ink, rows concatenated top to bottom and padded to a byte boundary.
 */

#include "quirewise/types/status.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bumped only for ABI-incompatible changes to the declarations below. */
#define QUIREWISE_JBIG2_ABI_VERSION 1u

/* ABI version of the linked library. */
uint32_t qwjbig2_abi_version(void);

/* Packed byte size of one bitmap row (kept for symmetry with the callers). */
size_t qwjbig2_row_bytes(uint32_t width);

/*
 * Reads the page dimensions from a JBIG2 stream without decoding it.
 * Returns 1 and writes both dimensions on success; 0 when the stream has no
 * usable page information segment. Either dimension pointer may be NULL.
 */
QwStatus qwjbig2_probe(const uint8_t *data, size_t size, uint32_t *width,
                  uint32_t *height);

/* Upper bound for qwjbig2_encode output. */
size_t qwjbig2_encode_bound(uint32_t width, uint32_t height);

/*
 * Encodes packed bilevel rows as a single-page JBIG2 stream.
 * `bits_size` must be at least qwjbig2_row_bytes(width) * height.
 * Returns 1 on success and writes the byte length through `out_size`.
 */
QwStatus qwjbig2_encode(const uint8_t *bits, size_t bits_size, uint32_t width,
                   uint32_t height, uint8_t *out, size_t out_capacity,
                   size_t *out_size);

/*
 * Decodes a single-page JBIG2 stream into packed bilevel rows.
 * `width` and `height` must match the page information segment; the output
 * capacity must be at least qwjbig2_row_bytes(width) * height. On success the
 * function writes the page dimensions through `out_width`/`out_height`
 * (either pointer may be NULL).
 *
 * Call qwjbig2_probe first when the dimensions are not known in advance.
 * Returns 1 on success, 0 for malformed or unsupported streams.
 */
QwStatus qwjbig2_decode(const uint8_t *data, size_t size, uint32_t width,
                   uint32_t height, uint8_t *out, size_t out_capacity,
                   uint32_t *out_width, uint32_t *out_height);

#ifdef __cplusplus
}
#endif

#endif /* QUIREWISE_JBIG2_H */
