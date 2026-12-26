/*
 * JBIG2 symbol dictionary and text region decoding (arithmetic variants).
 *
 * Scope: SDHUFF = 0, SDREFAGG = 0 (direct-coded symbols), SBHUFF = 0,
 * SBREFINE = 0. Symbol bitmaps may use generic-region templates 0 and 2;
 * text regions are decoded with the arithmetic integer procedures of
 * Annex A and drawn with the OR/AND/XOR/XNOR operators. Huffman variants,
 * aggregate/refinement coding and transposed text are reported as
 * unsupported by returning 0.
 */

typedef struct {
    uint8_t *bits;
    size_t stride;
    uint32_t width;
    uint32_t height;
} QwJb2Bitmap;

static void qw_jb2_bitmap_free(QwJb2Bitmap *bitmap) {
    if (bitmap != NULL) {
        free(bitmap->bits);
        bitmap->bits = NULL;
        bitmap->stride = 0u;
        bitmap->width = 0u;
        bitmap->height = 0u;
    }
}

static int qw_jb2_bitmap_alloc(QwJb2Bitmap *bitmap, uint32_t width,
                               uint32_t height) {
    memset(bitmap, 0, sizeof(*bitmap));
    if (width == 0u || height == 0u) {
        return 0;
    }
    bitmap->stride = ((size_t)width + 7u) / 8u;
    if (height > SIZE_MAX / bitmap->stride ||
        bitmap->stride * height > 64u * 1024u * 1024u) {
        return 0;
    }
    bitmap->bits = (uint8_t *)calloc(bitmap->stride, height);
    if (bitmap->bits == NULL) {
        return 0;
    }
    bitmap->width = width;
    bitmap->height = height;
    return 1;
}

static int qw_jb2_pixel(const QwJb2Bitmap *bitmap, long x, long y) {
    if (x < 0 || y < 0 || (uint32_t)x >= bitmap->width ||
        (uint32_t)y >= bitmap->height) {
        return 0;
    }
    return (bitmap->bits[(size_t)y * bitmap->stride + (size_t)x / 8u] >>
            (7u - ((unsigned)x & 7u))) &
           1;
}

/* Template 0 and template 2 context gathering (see T.88 6.2.5). */
static uint32_t qw_jb2_context10(const QwJb2Bitmap *bitmap, long x, long y,
                                 int template_id, const int atx[4],
                                 const int aty[4]) {
    if (template_id == 0) {
        uint32_t context = 0u;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 1, y) << 0;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 2, y) << 1;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 3, y) << 2;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 4, y) << 3;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + atx[0], y + aty[0]) << 4;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + 2, y - 1) << 5;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + 1, y - 1) << 6;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x, y - 1) << 7;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 1, y - 1) << 8;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 2, y - 1) << 9;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + atx[1], y + aty[1])
                   << 10;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + atx[2], y + aty[2])
                   << 11;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + 1, y - 2) << 12;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x, y - 2) << 13;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 1, y - 2) << 14;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + atx[3], y + aty[3])
                   << 15;
        return context;
    }
    if (template_id == 1) {
        uint32_t context = 0u;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 1, y) << 0;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 2, y) << 1;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 3, y) << 2;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + atx[0], y + aty[0]) << 3;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + 2, y - 1) << 4;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + 1, y - 1) << 5;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x, y - 1) << 6;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 1, y - 1) << 7;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 2, y - 1) << 8;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + 2, y - 2) << 9;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + 1, y - 2) << 10;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x, y - 2) << 11;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 1, y - 2) << 12;
        return context;
    }
    if (template_id == 2) {
        uint32_t context = 0u;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 1, y) << 0;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 2, y) << 1;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + atx[0], y + aty[0]) << 2;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + 1, y - 1) << 3;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x, y - 1) << 4;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 1, y - 1) << 5;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 2, y - 1) << 6;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + 1, y - 2) << 7;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x, y - 2) << 8;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 1, y - 2) << 9;
        return context;
    }
    if (template_id == 3) {
        uint32_t context = 0u;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 1, y) << 0;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 2, y) << 1;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 3, y) << 2;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 4, y) << 3;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + atx[0], y + aty[0]) << 4;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x + 1, y - 1) << 5;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x, y - 1) << 6;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 1, y - 1) << 7;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 2, y - 1) << 8;
        context |= (uint32_t)qw_jb2_pixel(bitmap, x - 3, y - 1) << 9;
        return context;
    }
    return 0xFFFFFFFFu;
}

static int qw_jb2_decode_bitmap(QwJb2MqDecoder *mq, QwJb2Context *contexts,
                                int template_id, const int atx[4],
                                const int aty[4], QwJb2Bitmap *bitmap) {
    uint32_t y;
    for (y = 0; y < bitmap->height; y++) {
        uint32_t x;
        for (x = 0; x < bitmap->width; x++) {
            uint32_t context =
                qw_jb2_context10(bitmap, (long)x, (long)y, template_id, atx,
                                 aty);
            int bit;
            if (context == 0xFFFFFFFFu) {
                return 0;
            }
            bit = qw_jb2_mq_decode(mq, &contexts[context]);
            if (bit) {
                bitmap->bits[(size_t)y * bitmap->stride + (size_t)x / 8u] |=
                    (uint8_t)(0x80u >> (x & 7u));
            }
        }
    }
    return 1;
}

/* Refinement helpers are defined after this include (jbig2_refine_inc.h). */
#define QW_JB2_REFINE_CONTEXTS 8192u
static int32_t qw_jb2_refine_floor_half(int32_t value);
static int qw_jb2_decode_refinement(QwJb2MqDecoder *mq,
                                    QwJb2Context *contexts,
                                    const QwJb2Bitmap *reference, int32_t dx,
                                    int32_t dy, int template_id,
                                    const int at[4], int tpgron,
                                    QwJb2Bitmap *out);

/* ------------------------------------------------- integer arithmetic (A.2) */

typedef struct {
    QwJb2Context contexts[512];
} QwJb2IntModel;

/* Returns 1 when a value (or OOB) was decoded, writing it to *value;
 * OOB is encoded as INT32_MIN (the caller checks with qw_jb2_is_oob). */
typedef struct {
    QwJb2IntModel iadt;
    QwJb2IntModel iafs;
    QwJb2IntModel iads;
    QwJb2IntModel iait;
    QwJb2IntModel iari;
    QwJb2IntModel iardw;
    QwJb2IntModel iardh;
    QwJb2IntModel iardx;
    QwJb2IntModel iardy;
    QwJb2Context *iaid;
    unsigned code_length;
} QwJb2TextCoder;

static int qw_jb2_text_coder_init(QwJb2TextCoder *coder,
                                  unsigned code_length) {
    memset(coder, 0, sizeof(*coder));
    coder->code_length = code_length;
    if (code_length > 31u) {
        return 0;
    }
    coder->iaid = (QwJb2Context *)calloc(1u << code_length,
                                         sizeof(QwJb2Context));
    return coder->iaid != NULL;
}

static void qw_jb2_text_coder_free(QwJb2TextCoder *coder) {
    free(coder->iaid);
    coder->iaid = NULL;
}

static unsigned qw_jb2_text_code_length(size_t symbol_count) {
    unsigned code_length = 0u;
    while ((1u << code_length) < symbol_count && code_length < 31u) {
        code_length++;
    }
    return code_length;
}

static int qw_jb2_text_decode_body(
    QwJb2MqDecoder *mq, QwJb2Context *gr_contexts, QwJb2TextCoder *coder,
    const QwJb2Bitmap *symbols, size_t symbol_count, uint32_t region_width,
    uint32_t region_height, uint32_t instances, int log_strips, int refcorner,
    int transposed, int combop, int defpixel, int ds_offset, int sb_refine,
    int sbrtemplate, const int sbrat[4], QwJb2Bitmap *region);

static int qw_jb2_text_decode_body_huff(
    QwJb2BitReader *reader, const QwJb2HuffTable *fs,
    const QwJb2HuffTable *ds, const QwJb2HuffTable *dt,
    const QwJb2HuffTable *symbol_table, int uniform_id_len,
    const QwJb2Bitmap *symbols, size_t symbol_count, uint32_t region_width,
    uint32_t region_height, uint32_t instances, int log_strips,
    int refcorner, int transposed, int combop, int defpixel, int ds_offset,
    int sb_refine, int refine_template, const int sbrat[4],
    QwJb2Context *gr_contexts, const QwJb2HuffTable *rdw_table,
    const QwJb2HuffTable *rdh_table, const QwJb2HuffTable *rdx_table,
    const QwJb2HuffTable *rdy_table, const QwJb2HuffTable *rsize_table,
    QwJb2Bitmap *region);

#define QW_JB2_OOB ((int32_t)0x80000000)

static int qw_jb2_int_decode(QwJb2MqDecoder *mq, QwJb2IntModel *model,
                             int32_t *value) {
    int prev = 1;
    int sign;
    int bit;
    int n_tail;
    int offset;
    uint64_t v = 0;
    int i;

#ifdef QW_JB2_DEBUG
    fprintf(stderr, "INT start C=%08x A=%04x CT=%d i1=%u/%u i3=%u/%u\n", mq->c, mq->a, mq->ct, model->contexts[1].index, model->contexts[1].mps, model->contexts[3].index, model->contexts[3].mps);
#endif
    sign = qw_jb2_mq_decode(mq, &model->contexts[prev]);
#ifdef QW_JB2_DEBUG
    fprintf(stderr, "INT sign=%d C=%08x A=%04x CT=%d\n", sign, mq->c, mq->a, mq->ct);
#endif
    prev = (prev << 1) | sign;
    bit = qw_jb2_mq_decode(mq, &model->contexts[prev]);
    prev = (prev << 1) | bit;
    if (bit) {
        bit = qw_jb2_mq_decode(mq, &model->contexts[prev]);
        prev = (prev << 1) | bit;
        if (bit) {
            bit = qw_jb2_mq_decode(mq, &model->contexts[prev]);
            prev = (prev << 1) | bit;
            if (bit) {
                bit = qw_jb2_mq_decode(mq, &model->contexts[prev]);
                prev = (prev << 1) | bit;
                if (bit) {
                    bit = qw_jb2_mq_decode(mq, &model->contexts[prev]);
                    prev = (prev << 1) | bit;
                    if (bit) {
                        n_tail = 32;
                        offset = 4436;
                    } else {
                        n_tail = 12;
                        offset = 340;
                    }
                } else {
                    n_tail = 8;
                    offset = 84;
                }
            } else {
                n_tail = 6;
                offset = 20;
            }
        } else {
            n_tail = 4;
            offset = 4;
        }
    } else {
        n_tail = 2;
        offset = 0;
    }
    for (i = 0; i < n_tail; i++) {
        bit = qw_jb2_mq_decode(mq, &model->contexts[prev]);
#ifdef QW_JB2_DEBUG
        fprintf(stderr, "INT tail%d=%d C=%08x A=%04x CT=%d\n", i, bit, mq->c, mq->a, mq->ct);
#endif
        prev = ((prev << 1) & 511) | (prev & 256) | bit;
        v = (v << 1) | (uint64_t)bit;
    }
    {
        int64_t result = (int64_t)v + (int64_t)offset;
        if (sign) {
            if (result == 0) {
                *value = QW_JB2_OOB;
                return 1;
            }
            result = -result;
        }
        if (result < INT32_MIN || result > INT32_MAX) {
            *value = QW_JB2_OOB;
            return 1;
        }
        *value = (int32_t)result;
    }
    return 1;
}

static int qw_jb2_iaid_decode(QwJb2MqDecoder *mq, QwJb2Context *contexts,
                              unsigned int code_length, uint32_t *value) {
    uint32_t prev = 1u;
    unsigned int i;
    if (code_length == 0u || code_length > 31u) {
        return 0;
    }
    for (i = 0; i < code_length; i++) {
        int bit = qw_jb2_mq_decode(mq, &contexts[prev]);
        prev = (prev << 1) | (uint32_t)bit;
    }
    prev -= 1u << code_length;
    *value = prev;
    return 1;
}

/* ------------------------------------------------------ symbol dictionary */

typedef struct {
    QwJb2Bitmap *symbols;
    size_t count;
    uint32_t segment;
    QwJb2Context *gb_contexts; /* saved when the retained flag is set */
    QwJb2Context *gr_contexts; /* refinement statistics, same rules */
} QwJb2SymbolSet;

static void qw_jb2_symbol_set_free(QwJb2SymbolSet *set) {
    size_t i;
    if (set == NULL) {
        return;
    }
    for (i = 0; i < set->count; i++) {
        qw_jb2_bitmap_free(&set->symbols[i]);
    }
    free(set->symbols);
    free(set->gb_contexts);
    free(set->gr_contexts);
    set->symbols = NULL;
    set->gb_contexts = NULL;
    set->gr_contexts = NULL;
    set->count = 0u;
}

static uint32_t qw_jb2_read_u32_be(const uint8_t *data) {
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
           ((uint32_t)data[2] << 8) | (uint32_t)data[3];
}

static int qw_jb2_template_bits(int template_id) {
    switch (template_id) {
    case 0:
        return 16;
    case 1:
        return 13;
    case 2:
    case 3:
        return 10;
    default:
        return 0;
    }
}

static int qw_jb2_bitmap_copy(QwJb2Bitmap *destination,
                              const QwJb2Bitmap *source) {
    if (!qw_jb2_bitmap_alloc(destination, source->width, source->height)) {
        return 0;
    }
    memcpy(destination->bits, source->bits,
           destination->stride * destination->height);
    return 1;
}

static int qw_jb2_huff_build_select(int select, const QwJb2HuffSpec *first,
                                     const QwJb2HuffSpec *second,
                                     QwJb2HuffTable *table) {
    if (select == 0) {
        return qw_jb2_huff_build(first, table);
    }
    if (select == 1) {
        return qw_jb2_huff_build(second, table);
    }
    return 0;
}

static int qw_jb2_decode_symbol_dict_huff(
    const uint8_t *data, size_t size, uint32_t segment_number,
    const QwJb2Bitmap *imports, size_t import_count,
    QwJb2SymbolSet *out) {
    uint16_t flags;
    int sd_refagg;
    int sdr_template;
    int table_select;
    int sdr_at[4] = {0, 0, 0, 0};
    size_t pos = 2u;
    uint32_t num_ex;
    uint32_t num_new;
    uint32_t limit;
    QwJb2HuffTable dh_table;
    QwJb2HuffTable dw_table;
    QwJb2HuffTable bm_table;
    QwJb2HuffTable ex_table;
    QwJb2HuffTable agg_table;
    QwJb2HuffTable rdx_table;
    QwJb2HuffTable rdy_table;
    QwJb2HuffTable rsize_table;
    QwJb2HuffTable fs_table;
    QwJb2HuffTable ds_table;
    QwJb2HuffTable dt_table;
    QwJb2HuffTable rdw_table;
    QwJb2HuffTable rdh_table;
    QwJb2Context *gr_contexts = NULL;
    QwJb2BitReader reader;
    QwJb2Bitmap *new_symbols = NULL;
    uint32_t *widths = NULL;
    uint32_t height = 0u;
    uint32_t decoded = 0u;
    uint8_t *export_flags = NULL;
    QwJb2Bitmap *exported = NULL;
    size_t exported_count = 0u;
    int status = 0;
    int mmr_atx[4] = {3, -3, 2, -2};
    int mmr_aty[4] = {-1, -1, -2, -2};

    memset(&dh_table, 0, sizeof(dh_table));
    memset(&dw_table, 0, sizeof(dw_table));
    memset(&bm_table, 0, sizeof(bm_table));
    memset(&ex_table, 0, sizeof(ex_table));
    memset(&agg_table, 0, sizeof(agg_table));
    memset(&rdx_table, 0, sizeof(rdx_table));
    memset(&rdy_table, 0, sizeof(rdy_table));
    memset(&rsize_table, 0, sizeof(rsize_table));
    memset(&fs_table, 0, sizeof(fs_table));
    memset(&ds_table, 0, sizeof(ds_table));
    memset(&dt_table, 0, sizeof(dt_table));
    memset(&rdw_table, 0, sizeof(rdw_table));
    memset(&rdh_table, 0, sizeof(rdh_table));
    memset(out, 0, sizeof(*out));
    if (size < 10u) {
        return 0;
    }
    flags = (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
    sd_refagg = (flags >> 1) & 1;
    sdr_template = (flags >> 12) & 1;
    if (!(flags & 1)) {
        return 0;
    }
    if (sd_refagg && !sdr_template) {
        if (size < 6u) {
            return 0;
        }
        sdr_at[0] = (int8_t)data[2];
        sdr_at[1] = (int8_t)data[3];
        sdr_at[2] = (int8_t)data[4];
        sdr_at[3] = (int8_t)data[5];
        pos = 6u;
    }
    if (pos + 8u > size) {
        return 0;
    }
    num_ex = qw_jb2_read_u32_be(data + pos);
    num_new = qw_jb2_read_u32_be(data + pos + 4u);
    pos += 8u;
    if (num_ex > 4194304u || num_new > 4194304u) {
        return 0;
    }
    limit = (uint32_t)import_count + num_new;

#ifdef QW_JB2_DEBUG
    fprintf(stderr, "symhuff flags=%04x ex=%u new=%u pos=%zu limit=%u\n", flags, num_ex, num_new, pos, limit);
#endif
    table_select = (flags >> 2) & 3;
    if (!qw_jb2_huff_build_select(table_select, &qw_jb2_huff_spec_D,
                                  &qw_jb2_huff_spec_E, &dh_table)) {
        goto done_huff;
    }
    table_select = (flags >> 4) & 3;
    if (!qw_jb2_huff_build_select(table_select, &qw_jb2_huff_spec_B,
                                  &qw_jb2_huff_spec_C, &dw_table)) {
        goto done_huff;
    }
    if (flags & 0x0040) {
        /* Custom BMSIZE tables need the code table segment. */
        goto done_huff;
    }
    if (!qw_jb2_huff_build(&qw_jb2_huff_spec_A, &bm_table)) {
        goto done_huff;
    }
    if (!qw_jb2_huff_build(&qw_jb2_huff_spec_A, &ex_table)) {
        goto done_huff;
    }
    if (sd_refagg) {
        if ((flags & 0x0080) ||
            !qw_jb2_huff_build(&qw_jb2_huff_spec_A, &agg_table) ||
            !qw_jb2_huff_build(&qw_jb2_huff_spec_O, &rdx_table) ||
            !qw_jb2_huff_build(&qw_jb2_huff_spec_O, &rdy_table) ||
            !qw_jb2_huff_build(&qw_jb2_huff_spec_A, &rsize_table) ||
            !qw_jb2_huff_build(&qw_jb2_huff_spec_F, &fs_table) ||
            !qw_jb2_huff_build(&qw_jb2_huff_spec_H, &ds_table) ||
            !qw_jb2_huff_build(&qw_jb2_huff_spec_K, &dt_table) ||
            !qw_jb2_huff_build(&qw_jb2_huff_spec_O, &rdw_table) ||
            !qw_jb2_huff_build(&qw_jb2_huff_spec_O, &rdh_table)) {
            goto done_huff;
        }
        gr_contexts = (QwJb2Context *)calloc(QW_JB2_REFINE_CONTEXTS,
                                             sizeof(QwJb2Context));
        if (gr_contexts == NULL) {
            goto done_huff;
        }
    }
    new_symbols = (QwJb2Bitmap *)calloc(num_new ? num_new : 1u,
                                        sizeof(QwJb2Bitmap));
    widths = (uint32_t *)calloc(num_new ? num_new : 1u, sizeof(uint32_t));
    export_flags = (uint8_t *)calloc(limit ? limit : 1u, 1u);
    if (new_symbols == NULL || widths == NULL || export_flags == NULL) {
        goto done_huff;
    }
    reader.data = data + pos;
    reader.size = size - pos;
    reader.bit = 0u;
    reader.error = 0;
    while (decoded < num_new) {
        int32_t hcdh;
        uint32_t class_first = decoded;
        uint32_t class_width = 0u;
        uint32_t symwidth = 0u;
        if (qw_jb2_huff_get(&reader, &dh_table, &hcdh) != 1) {
            goto done_huff;
        }
        height = (uint32_t)((int64_t)height + hcdh);
#ifdef QW_JB2_DEBUG
        fprintf(stderr, "symhuff class hcdh=%d height=%u decoded=%u\n", hcdh, height, decoded);
#endif
        if (height == 0u || height > 1048576u) {
            goto done_huff;
        }
        for (;;) {
            int32_t dw;
            int status_get = qw_jb2_huff_get(&reader, &dw_table, &dw);
#ifdef QW_JB2_DEBUG
            fprintf(stderr, "symhuff DW status=%d value=%d bit=%zu\n", status_get, dw, reader.bit);
#endif
            if (status_get == 2) {
                break;
            }
            if (status_get != 1) {
                goto done_huff;
            }
            if (decoded >= num_new) {
                goto done_huff;
            }
            symwidth = (uint32_t)((int64_t)symwidth + dw);
            if (symwidth == 0u || symwidth > 1048576u) {
                goto done_huff;
            }
            widths[decoded] = symwidth;
            class_width += symwidth;
            if (sd_refagg) {
                int32_t aggregate;
                uint32_t symcodelen = 0u;
                uint32_t reference_id;
                int32_t rdx;
                int32_t rdy;
                int32_t bmsize_value;
                const QwJb2Bitmap *reference;
                size_t byte_pos;
                QwJb2MqDecoder refine_mq;
                if (qw_jb2_huff_get(&reader, &agg_table, &aggregate) != 1 ||
                    aggregate < 1) {
                    goto done_huff;
                }
                while ((1u << symcodelen) < limit && symcodelen < 31u) {
                    symcodelen++;
                }
                if (symcodelen == 0u) {
                    symcodelen = 1u;
                }
                if (aggregate > 1) {
                    QwJb2Bitmap *agg_symbols;
                    size_t agg_count = import_count + decoded;
                    size_t agg_index;
                    int ok;
                    agg_symbols = (QwJb2Bitmap *)calloc(
                        agg_count != 0u ? agg_count : 1u,
                        sizeof(QwJb2Bitmap));
                    if (agg_symbols == NULL) {
                        goto done_huff;
                    }
                    for (agg_index = 0u; agg_index < import_count;
                         agg_index++) {
                        agg_symbols[agg_index] = imports[agg_index];
                    }
                    for (agg_index = 0u; agg_index < decoded; agg_index++) {
                        agg_symbols[import_count + agg_index] =
                            new_symbols[agg_index];
                    }
                    if (!qw_jb2_bitmap_alloc(&new_symbols[decoded], symwidth,
                                             height)) {
                        free(agg_symbols);
                        goto done_huff;
                    }
#ifdef QW_JB2_DEBUG
                    fprintf(stderr, "symhuff aggregate=%d symcodelen=%u w=%u h=%u bit=%zu\n", aggregate, symcodelen, symwidth, height, reader.bit);
#endif
                    ok = qw_jb2_text_decode_body_huff(
                        &reader, &fs_table, &ds_table, &dt_table, NULL,
                        (int)symcodelen, agg_symbols, agg_count, symwidth,
                        height, (uint32_t)aggregate, 0, 1, 0, 0, 0, 0, 1,
                        sdr_template, sdr_at, gr_contexts, &rdw_table,
                        &rdh_table, &rdx_table, &rdy_table, &rsize_table,
                        &new_symbols[decoded]);
                    free(agg_symbols);
#ifdef QW_JB2_DEBUG
                    fprintf(stderr, "symhuff aggregate ok=%d bit=%zu\n", ok, reader.bit);
#endif
                    if (!ok) {
                        goto done_huff;
                    }
                    goto symbol_done;
                }
                reference_id = qw_jb2_bits(&reader, (int)symcodelen);
                if (reader.error ||
                    reference_id >= import_count + decoded ||
                    qw_jb2_huff_get(&reader, &rdx_table, &rdx) != 1 ||
                    qw_jb2_huff_get(&reader, &rdy_table, &rdy) != 1 ||
                    qw_jb2_huff_get(&reader, &rsize_table,
                                    &bmsize_value) != 1 ||
                    bmsize_value < 0) {
                    goto done_huff;
                }
                qw_jb2_bits_align(&reader);
                byte_pos = reader.bit >> 3;
                if (byte_pos + (size_t)bmsize_value > reader.size) {
                    goto done_huff;
                }
                if (!qw_jb2_bitmap_alloc(&new_symbols[decoded], symwidth,
                                         height)) {
                    goto done_huff;
                }
                reference = reference_id < import_count
                                ? &imports[reference_id]
                                : &new_symbols[reference_id - import_count];
                qw_jb2_mq_init(&refine_mq, reader.data + byte_pos,
                               (size_t)bmsize_value);
                if (!qw_jb2_decode_refinement(
                        &refine_mq, gr_contexts, reference, rdx, rdy,
                        sdr_template, sdr_at, 0, &new_symbols[decoded])) {
                    goto done_huff;
                }
                reader.bit += (size_t)bmsize_value * 8u;
            }
symbol_done:
#ifdef QW_JB2_DEBUG
            fprintf(stderr, "symhuff symbol %u w=%u dw=%d%s\n", decoded, symwidth, dw, sd_refagg ? " (refined)" : "");
#endif
            decoded++;
        }
        if (decoded == class_first) {
            goto done_huff;
        }
        if (!sd_refagg) {
            int32_t bmsize_value;
            size_t byte_pos;
            int32_t get_status = qw_jb2_huff_get(&reader, &bm_table,
                                                 &bmsize_value);
            QwJb2Bitmap collective;
            memset(&collective, 0, sizeof(collective));
            if (get_status != 1 || bmsize_value < 0) {
                goto done_huff;
            }
            qw_jb2_bits_align(&reader);
            byte_pos = reader.bit >> 3;
            if (class_width > 1048576u) {
                goto done_huff;
            }
            if (!qw_jb2_bitmap_alloc(&collective, class_width, height)) {
                goto done_huff;
            }
#ifdef QW_JB2_DEBUG
            fprintf(stderr, "symhuff bmsize=%d class_width=%u height=%u bit=%zu\n", bmsize_value, class_width, height, reader.bit);
#endif
            if (bmsize_value == 0) {
                size_t need = collective.stride * (size_t)height;
                if (byte_pos + need > reader.size) {
                    qw_jb2_bitmap_free(&collective);
                    goto done_huff;
                }
                memcpy(collective.bits, reader.data + byte_pos, need);
                reader.bit += need * 8u;
            } else {
                if (!qw_jb2_decode_generic(
                        reader.data + byte_pos, (size_t)bmsize_value,
                        class_width, height, collective.bits,
                        collective.stride, 1, 0, mmr_atx, mmr_aty, 0)) {
                    qw_jb2_bitmap_free(&collective);
                    goto done_huff;
                }
                reader.bit += (size_t)bmsize_value * 8u;
            }
            {
                uint32_t i;
                uint32_t x = 0u;
                for (i = class_first; i < decoded; i++) {
                    uint32_t w = widths[i];
                    uint32_t row;
                    if (!qw_jb2_bitmap_alloc(&new_symbols[i], w, height)) {
                        qw_jb2_bitmap_free(&collective);
                        goto done_huff;
                    }
                    for (row = 0u; row < height; row++) {
                        uint32_t column;
                        for (column = 0u; column < w; column++) {
                            if (qw_jb2_pixel(&collective,
                                             (long)(x + column),
                                             (long)row)) {
                                new_symbols[i].bits[
                                    (size_t)row * new_symbols[i].stride +
                                    column / 8u] |=
                                    (uint8_t)(0x80u >> (column & 7u));
                            }
                        }
                    }
                    x += w;
#ifdef QW_JB2_DEBUG
                    {
                        uint32_t br, bc, black = 0;
                        for (br = 0; br < new_symbols[i].height; br++) {
                            for (bc = 0; bc < new_symbols[i].width; bc++) {
                                black += qw_jb2_pixel(&new_symbols[i], (long)bc, (long)br) ? 1u : 0u;
                            }
                        }
                        fprintf(stderr, "symhuff glyph %u %ux%u black=%u\n", i, new_symbols[i].width, new_symbols[i].height, black);
                    }
#endif
                }
            }
            qw_jb2_bitmap_free(&collective);
        }
    }
    {
        uint32_t exindex = 0u;
        uint8_t curexflag = 0u;
        while (exindex < limit) {
            int32_t run;
            uint32_t i;
            if (qw_jb2_huff_get(&reader, &ex_table, &run) != 1 ||
                run < 0) {
#ifdef QW_JB2_DEBUG
                fprintf(stderr, "symhuff export run failed bit=%zu err=%d\n", reader.bit, reader.error);
#endif
                goto done_huff;
            }
            if ((uint32_t)run > limit - exindex) {
                run = (int32_t)(limit - exindex);
            }
            for (i = 0u; i < (uint32_t)run; i++) {
                export_flags[exindex++] = curexflag;
            }
            curexflag ^= 1u;
        }
    }
    exported = (QwJb2Bitmap *)calloc(limit ? limit : 1u, sizeof(QwJb2Bitmap));
    if (exported == NULL) {
        goto done_huff;
    }
    {
        uint32_t i;
        size_t index = 0u;
        for (i = 0u; i < limit; i++) {
            if (!export_flags[i]) {
                continue;
            }
            if (i < import_count) {
                if (!qw_jb2_bitmap_copy(&exported[index], &imports[i])) {
                    goto done_huff;
                }
                index++;
            } else {
                exported[index++] = new_symbols[i - import_count];
                new_symbols[i - import_count].bits = NULL;
            }
        }
        out->symbols = exported;
        out->count = index;
        out->segment = segment_number;
        exported = NULL;
        exported_count = index;
    }
    status = 1;
done_huff:
    qw_jb2_huff_free(&dh_table);
    qw_jb2_huff_free(&dw_table);
    qw_jb2_huff_free(&bm_table);
    qw_jb2_huff_free(&ex_table);
    qw_jb2_huff_free(&agg_table);
    qw_jb2_huff_free(&rdx_table);
    qw_jb2_huff_free(&rdy_table);
    qw_jb2_huff_free(&rsize_table);
    qw_jb2_huff_free(&fs_table);
    qw_jb2_huff_free(&ds_table);
    qw_jb2_huff_free(&dt_table);
    qw_jb2_huff_free(&rdw_table);
    qw_jb2_huff_free(&rdh_table);
    free(gr_contexts);
    if (new_symbols != NULL) {
        uint32_t i;
        for (i = 0u; i < num_new; i++) {
            qw_jb2_bitmap_free(&new_symbols[i]);
        }
        free(new_symbols);
    }
    if (exported != NULL) {
        uint32_t i;
        for (i = 0u; i < exported_count; i++) {
            qw_jb2_bitmap_free(&exported[i]);
        }
        free(exported);
    }
    free(widths);
    free(export_flags);
    (void)segment_number;
    return status;
}

static int qw_jb2_decode_symbol_dict(const uint8_t *data, size_t size,
                                     uint32_t segment_number,
                                     const QwJb2Bitmap *imports,
                                     size_t import_count,
                                     const QwJb2Context *inherited_contexts,
                                     const QwJb2Context *inherited_gr,
                                     QwJb2SymbolSet *out) {
    uint16_t flags;
    int sd_huff;
    int sd_refagg;
    int context_used;
    int context_retained;
    int template_id;
    int refinement_template;
    int sdr_template;
    int sdr_at[4] = {0, 0, 0, 0};
    size_t pos = 2u;
    int atx[4] = {3, -3, 2, -2};
    int aty[4] = {-1, -1, -2, -2};
    uint32_t num_ex;
    uint32_t num_new;
    uint32_t limit;
    QwJb2Bitmap *new_symbols = NULL;
    uint32_t decoded = 0u;
    QwJb2MqDecoder mq;
    QwJb2Context *contexts = NULL;
    QwJb2IntModel iadh;
    QwJb2IntModel iadw;
    QwJb2IntModel iaex;
    QwJb2IntModel iaai;
    QwJb2Context *gr_contexts = NULL;
    QwJb2TextCoder text_coder;
    uint32_t code_length = 0u;
    int had_aggregate = 0;
    int32_t height = 0;
    int status = 0;

    memset(&text_coder, 0, sizeof(text_coder));
    memset(out, 0, sizeof(*out));
    if (size < 2u) {
        return 0;
    }
    flags = (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
    sd_huff = flags & 1;
    sd_refagg = (flags >> 1) & 1;
    template_id = (flags >> 10) & 3;
    sdr_template = (flags >> 12) & 1;
    context_used = (flags >> 8) & 1;
    context_retained = (flags >> 9) & 1;
    refinement_template = sdr_template;
#ifdef QW_JB2_DEBUG
    fprintf(stderr,
            "symdict seg=%u flags=%04X huff=%d refagg=%d template=%d "
            "ctx_used=%d ctx_ret=%d imports=%zu\n",
            segment_number, flags, sd_huff, sd_refagg, template_id,
            context_used, context_retained, import_count);
#endif
    if (sd_huff) {
        return qw_jb2_decode_symbol_dict_huff(data, size, segment_number,
                                              imports, import_count, out);
    }
    if (template_id > 3) {
        return 0;
    }
    if (context_used &&
        (inherited_contexts == NULL || inherited_gr == NULL)) {
        return 0;
    }
    {
        size_t at_bytes = template_id == 0 ? 8u : 2u;
        if (pos + at_bytes > size) {
            return 0;
        }
        if (template_id == 0) {
            atx[0] = (int8_t)data[pos + 0u];
            aty[0] = (int8_t)data[pos + 1u];
            atx[1] = (int8_t)data[pos + 2u];
            aty[1] = (int8_t)data[pos + 3u];
            atx[2] = (int8_t)data[pos + 4u];
            aty[2] = (int8_t)data[pos + 5u];
            atx[3] = (int8_t)data[pos + 6u];
            aty[3] = (int8_t)data[pos + 7u];
        } else {
            atx[0] = (int8_t)data[pos + 0u];
            aty[0] = (int8_t)data[pos + 1u];
            atx[1] = atx[2] = atx[3] = 0;
            aty[1] = aty[2] = aty[3] = 0;
        }
        pos += at_bytes;
    }
    if (sd_refagg && !sdr_template) {
        if (pos + 4u > size) {
            return 0;
        }
        sdr_at[0] = (int8_t)data[pos + 0u];
        sdr_at[1] = (int8_t)data[pos + 1u];
        sdr_at[2] = (int8_t)data[pos + 2u];
        sdr_at[3] = (int8_t)data[pos + 3u];
        pos += 4u;
    }
    if (pos + 8u > size) {
        return 0;
    }
    num_ex = qw_jb2_read_u32_be(data + pos);
    num_new = qw_jb2_read_u32_be(data + pos + 4u);
    pos += 8u;
#ifdef QW_JB2_DEBUG
    fprintf(stderr, "symdict ex=%u new=%u pos=%zu\n", num_ex, num_new, pos);
#endif
    if (num_new > 65535u || import_count > 65535u) {
        return 0;
    }
    limit = (uint32_t)import_count + num_new;
    if (limit == 0u) {
        if (num_ex != 0u) {
            return 0;
        }
        out->segment = segment_number;
        if (context_retained) {
            /* nothing was decoded, but keep the zero statistics */
            out->gb_contexts = (QwJb2Context *)calloc(
                1u << qw_jb2_template_bits(template_id),
                sizeof(QwJb2Context));
            if (out->gb_contexts == NULL) {
                return 0;
            }
        }
        return 1;
    }
    new_symbols = (QwJb2Bitmap *)calloc(num_new ? num_new : 1u,
                                        sizeof(QwJb2Bitmap));
    contexts = (QwJb2Context *)calloc(1u << qw_jb2_template_bits(template_id),
                                      sizeof(QwJb2Context));
    if (new_symbols == NULL || contexts == NULL) {
        free(new_symbols);
        free(contexts);
        return 0;
    }
    if (inherited_contexts != NULL) {
        memcpy(contexts, inherited_contexts,
               (size_t)(1u << qw_jb2_template_bits(template_id)) *
                   sizeof(QwJb2Context));
    }
    gr_contexts = (QwJb2Context *)calloc(QW_JB2_REFINE_CONTEXTS,
                                         sizeof(QwJb2Context));
    if (gr_contexts == NULL) {
        free(new_symbols);
        free(contexts);
        return 0;
    }
    if (inherited_gr != NULL) {
        memcpy(gr_contexts, inherited_gr,
               QW_JB2_REFINE_CONTEXTS * sizeof(QwJb2Context));
    }
    if (sd_refagg) {
        while ((1u << code_length) < limit && code_length < 31u) {
            code_length++;
        }
        if (!qw_jb2_text_coder_init(&text_coder, code_length)) {
            free(gr_contexts);
            free(new_symbols);
            free(contexts);
            return 0;
        }
    }
    memset(&iadh, 0, sizeof(iadh));
    memset(&iadw, 0, sizeof(iadw));
    memset(&iaex, 0, sizeof(iaex));
    memset(&iaai, 0, sizeof(iaai));
    qw_jb2_mq_init(&mq, data + pos, size - pos);
    while (decoded < num_new) {
        int32_t hcdh;
        int32_t symwidth = 0;
        if (!qw_jb2_int_decode(&mq, &iadh, &hcdh) || hcdh == QW_JB2_OOB ||
            hcdh < -1048576 || hcdh > 1048576) {
            goto done;
        }
        height += hcdh;
#ifdef QW_JB2_DEBUG
        fprintf(stderr, "  height class dh=%d height=%d decoded=%u\n", hcdh,
                height, decoded);
#endif
        if (height <= 0 || height > 1048576) {
            goto done;
        }
        for (;;) {
            int32_t dw;
            QwJb2Bitmap *bitmap;
            if (!qw_jb2_int_decode(&mq, &iadw, &dw)) {
                goto done;
            }
#ifdef QW_JB2_DEBUG
            fprintf(stderr, "OUR DW=%d C=%08x A=%04x CT=%d iadw1=%u/%u iadw3=%u/%u\n", dw, mq.c, mq.a, mq.ct, iadw.contexts[1].index, iadw.contexts[1].mps, iadw.contexts[3].index, iadw.contexts[3].mps);
#endif
            if (dw == QW_JB2_OOB) {
                break;
            }
            if (decoded >= num_new) {
                goto done;
            }
            symwidth += dw;
            if (symwidth <= 0 || symwidth > 1048576) {
                goto done;
            }
            bitmap = &new_symbols[decoded];
            if (!qw_jb2_bitmap_alloc(bitmap, (uint32_t)symwidth,
                                     (uint32_t)height)) {
                goto done;
            }
            if (sd_refagg) {
                int32_t aggregate;
                if (!qw_jb2_int_decode(&mq, &iaai, &aggregate) ||
                    aggregate == QW_JB2_OOB || aggregate < 1) {
                    goto done;
                }
                if (aggregate > 1) {
                    QwJb2Bitmap *agg_symbols;
                    had_aggregate = 1;
                    size_t agg_count = import_count + decoded;
                    size_t agg_index;
                    int ok;
                    agg_symbols = (QwJb2Bitmap *)calloc(
                        agg_count != 0u ? agg_count : 1u,
                        sizeof(QwJb2Bitmap));
                    if (agg_symbols == NULL) {
                        goto done;
                    }
                    for (agg_index = 0u; agg_index < import_count;
                         agg_index++) {
                        agg_symbols[agg_index] = imports[agg_index];
                    }
                    for (agg_index = 0u; agg_index < decoded; agg_index++) {
                        agg_symbols[import_count + agg_index] =
                            new_symbols[agg_index];
                    }
#ifdef QW_JB2_DEBUG
                    fprintf(stderr, "OUR MQ before C=%08x A=%04x CT=%d pos=%zu nw=%08x nb=%zu\n", mq.c, mq.a, mq.ct, mq.pos, mq.next_word, mq.next_word_bytes);
#endif
                    ok = qw_jb2_text_decode_body(
                        &mq, gr_contexts, &text_coder, agg_symbols, agg_count,
                        (uint32_t)symwidth, (uint32_t)height,
                        (uint32_t)aggregate, 0, 1, 0, 0, 0, 0, 1,
                        refinement_template, sdr_at, bitmap);
                    free(agg_symbols);
#ifdef QW_JB2_DEBUG
                    fprintf(stderr, "OUR MQ after C=%08x A=%04x CT=%d pos=%zu nw=%08x nb=%zu\n", mq.c, mq.a, mq.ct, mq.pos, mq.next_word, mq.next_word_bytes);
#endif
                    if (!ok) {
                        goto done;
                    }
                } else {
                    uint32_t reference_id;
                    int32_t rdx;
                    int32_t rdy;
                    const QwJb2Bitmap *reference;
                    if (!qw_jb2_iaid_decode(&mq, text_coder.iaid, code_length,
                                            &reference_id) ||
                        reference_id >= import_count + decoded ||
                        !qw_jb2_int_decode(&mq, &text_coder.iardx, &rdx) ||
                        !qw_jb2_int_decode(&mq, &text_coder.iardy, &rdy) ||
                        rdx == QW_JB2_OOB || rdy == QW_JB2_OOB) {
                        goto done;
                    }
#ifdef QW_JB2_DEBUG
                    fprintf(stderr,
                            "  agg1 id=%u rdx=%d rdy=%d rtpl=%d at=%d,%d,%d,%d\n",
                            reference_id, rdx, rdy, refinement_template,
                            sdr_at[0], sdr_at[1], sdr_at[2], sdr_at[3]);
#endif
                    reference = reference_id < import_count
                                    ? &imports[reference_id]
                                    : &new_symbols[reference_id - import_count];
                    if (!qw_jb2_decode_refinement(
                            &mq, gr_contexts, reference, rdx, rdy,
                            refinement_template, sdr_at, 0, bitmap)) {
                        goto done;
                    }
                }
            } else if (!qw_jb2_decode_bitmap(&mq, contexts, template_id, atx,
                                             aty, bitmap)) {
                goto done;
            }
            decoded++;
#ifdef QW_JB2_DEBUG
            fprintf(stderr, "OUR MQ after-symbol C=%08x A=%04x CT=%d pos=%zu\n", mq.c, mq.a, mq.ct, mq.pos);
            fprintf(stderr, "  symbol %u w=%d h=%d\n", decoded - 1u, symwidth,
                    height);
#endif
        }
    }
#ifdef QW_JB2_DEBUG
    fprintf(stderr, "OUR MQ pre-export C=%08x A=%04x CT=%d pos=%zu\n", mq.c, mq.a, mq.ct, mq.pos);
#endif
    if (had_aggregate) {
        int32_t terminator;
        if (!qw_jb2_int_decode(&mq, &iadh, &terminator) ||
            terminator != QW_JB2_OOB) {
#ifdef QW_JB2_DEBUG
            fprintf(stderr, "  aggregate terminator missing (%d)\n",
                    terminator);
#endif
            goto done;
        }
    }
    {
        uint8_t *export_flags = (uint8_t *)calloc(limit, 1u);
        uint32_t exindex = 0u;
        uint8_t curexflag = 0u;
        uint32_t i;
        size_t exported = 0u;
        if (export_flags == NULL) {
            goto done;
        }
        while (exindex < limit) {
            int32_t run;
#ifdef QW_JB2_DEBUG
            fprintf(stderr, "OUR MQ export C=%08x A=%04x CT=%d pos=%zu nw=%08x nb=%zu ctx0=%u/%u ctx1=%u/%u\n", mq.c, mq.a, mq.ct, mq.pos, mq.next_word, mq.next_word_bytes, iaex.contexts[0].index, iaex.contexts[0].mps, iaex.contexts[1].index, iaex.contexts[1].mps);
#endif
            if (!qw_jb2_int_decode(&mq, &iaex, &run)) {
                free(export_flags);
                goto done;
            }
#ifdef QW_JB2_DEBUG
            fprintf(stderr, "  export run=%d exindex=%u cure=%u\n", run,
                    exindex, curexflag);
#endif
            if (run == QW_JB2_OOB || run < 0) {
                free(export_flags);
                goto done;
            }
            if ((uint32_t)run > limit - exindex) {
                run = (int32_t)(limit - exindex);
            }
            for (i = 0; i < (uint32_t)run; i++) {
                export_flags[exindex++] = curexflag;
            }
            curexflag ^= 1u;
        }
        for (i = 0u; i < limit; i++) {
            if (export_flags[i]) {
                exported++;
            }
        }
        out->symbols = (QwJb2Bitmap *)calloc(exported ? exported : 1u,
                                             sizeof(QwJb2Bitmap));
        if (out->symbols == NULL) {
            free(export_flags);
            goto done;
        }
        for (i = 0u; i < limit; i++) {
            if (!export_flags[i]) {
                continue;
            }
            if (i < import_count) {
                if (!qw_jb2_bitmap_copy(&out->symbols[out->count],
                                        &imports[i])) {
                    free(export_flags);
                    goto done;
                }
            } else {
                out->symbols[out->count] = new_symbols[i - import_count];
                memset(&new_symbols[i - import_count], 0,
                       sizeof(new_symbols[i - import_count]));
            }
            out->count++;
        }
        out->segment = segment_number;
        free(export_flags);
    }
    if (context_retained) {
        out->gb_contexts = (QwJb2Context *)malloc(
            (size_t)(1u << qw_jb2_template_bits(template_id)) *
            sizeof(QwJb2Context));
        if (out->gb_contexts == NULL) {
            goto done;
        }
        memcpy(out->gb_contexts, contexts,
               (size_t)(1u << qw_jb2_template_bits(template_id)) *
                   sizeof(QwJb2Context));
        out->gr_contexts = (QwJb2Context *)malloc(
            QW_JB2_REFINE_CONTEXTS * sizeof(QwJb2Context));
        if (out->gr_contexts == NULL) {
            goto done;
        }
        memcpy(out->gr_contexts, gr_contexts,
               QW_JB2_REFINE_CONTEXTS * sizeof(QwJb2Context));
    }
    status = 1;
done:
    if (!status) {
        qw_jb2_symbol_set_free(out);
    }
    if (new_symbols != NULL) {
        uint32_t i;
        for (i = 0u; i < num_new; i++) {
            qw_jb2_bitmap_free(&new_symbols[i]);
        }
    }
    free(new_symbols);
    free(contexts);
    free(gr_contexts);
    qw_jb2_text_coder_free(&text_coder);
    return status;
}
