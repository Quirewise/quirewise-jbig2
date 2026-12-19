/* Main JBIG2 page decoder: page/stripe state, symbol and text region
 * implementations (included units), pattern/halftone, refinement, generic
 * regions and segment orchestration. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "internal/jbig2_internal.h"

#include "jbig2_huffman_inc.h"
#include "jbig2_symbols_inc.h"
#include "jbig2_refine_inc.h"
#include "jbig2_text_inc.h"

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
QW_JB2_LOCAL int qwjbig2_decode_impl(const uint8_t *data, size_t size, uint32_t width,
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
                /* A generic region can extend beyond a fixed page (e.g.
                 * the upper-bound height in an unknown-length segment).
                 * Keep its source stride but composite only visible pixels. */
                uint32_t rows = rh < page_height - ry ? rh : page_height - ry;
                uint32_t cols = rw < page_width - rx ? rw : page_width - rx;
                uint32_t row;
                for (row = 0; row < rows; row++) {
                    uint32_t col;
                    size_t page_row = (size_t)(ry + row) * stride;
                    size_t bit_row = (size_t)row * region_stride;
                    for (col = 0; col < cols; col++) {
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
