#ifndef QUIREWISE_JBIG2_INTERNAL_MMR_H
#define QUIREWISE_JBIG2_INTERNAL_MMR_H

/*
 * Private ITU-T T.6 (MMR / Group 4) decoder used by generic regions with
 * MMR = 1. Copied from the quirewise-ccitt implementation during the codec
 * extraction so this repository stays dependency-free; only the decoder entry
 * point is exposed here.
 */

#include <stddef.h>
#include <stdint.h>

size_t qwjbig2_mmr_row_bytes(uint32_t width);

int qwjbig2_mmr_g4_decode(const uint8_t *data, size_t size, uint32_t width,
                          uint32_t height, uint8_t *out, size_t out_capacity);

/* Encoder kept for the regression fixtures that build MMR generic regions. */
size_t qwjbig2_mmr_g4_bound(uint32_t width, uint32_t height);

int qwjbig2_mmr_g4_encode(const uint8_t *bits, size_t bits_size, uint32_t width,
                          uint32_t height, uint8_t *out, size_t out_capacity,
                          size_t *out_size);

#endif /* QUIREWISE_JBIG2_INTERNAL_MMR_H */
