/* ------------------------------------------------- generic refinement region (6.3) */

/* Refinement contexts are 13 bits at most. */
#ifndef QW_JB2_REFINE_CONTEXTS
#define QW_JB2_REFINE_CONTEXTS 8192u
#endif

static uint32_t qw_jb2_refine_context(const QwJb2Bitmap *image,
                                      const QwJb2Bitmap *reference, long x,
                                      long y, int32_t dx, int32_t dy,
                                      int template_id, const int at[4]) {
    uint32_t context = 0u;
    if (template_id == 0) {
        context |= (uint32_t)qw_jb2_pixel(image, x - 1, y) << 0;
        context |= (uint32_t)qw_jb2_pixel(image, x + 1, y - 1) << 1;
        context |= (uint32_t)qw_jb2_pixel(image, x, y - 1) << 2;
        context |= (uint32_t)qw_jb2_pixel(image, x + at[0], y + at[1]) << 3;
        context |= (uint32_t)qw_jb2_pixel(reference, x - dx + 1, y - dy + 1)
                   << 4;
        context |= (uint32_t)qw_jb2_pixel(reference, x - dx, y - dy + 1) << 5;
        context |= (uint32_t)qw_jb2_pixel(reference, x - dx - 1, y - dy + 1)
                   << 6;
        context |= (uint32_t)qw_jb2_pixel(reference, x - dx + 1, y - dy) << 7;
        context |= (uint32_t)qw_jb2_pixel(reference, x - dx, y - dy) << 8;
        context |= (uint32_t)qw_jb2_pixel(reference, x - dx - 1, y - dy) << 9;
        context |= (uint32_t)qw_jb2_pixel(reference, x - dx + 1, y - dy - 1)
                   << 10;
        context |= (uint32_t)qw_jb2_pixel(reference, x - dx, y - dy - 1) << 11;
        context |= (uint32_t)qw_jb2_pixel(reference, x - dx + at[2],
                                          y - dy + at[3])
                   << 12;
        return context;
    }
    /* template 1 (10 bits, no AT pixels) */
    context |= (uint32_t)qw_jb2_pixel(image, x - 1, y) << 0;
    context |= (uint32_t)qw_jb2_pixel(image, x + 1, y - 1) << 1;
    context |= (uint32_t)qw_jb2_pixel(image, x, y - 1) << 2;
    context |= (uint32_t)qw_jb2_pixel(image, x - 1, y - 1) << 3;
    context |= (uint32_t)qw_jb2_pixel(reference, x - dx + 1, y - dy + 1) << 4;
    context |= (uint32_t)qw_jb2_pixel(reference, x - dx, y - dy + 1) << 5;
    context |= (uint32_t)qw_jb2_pixel(reference, x - dx + 1, y - dy) << 6;
    context |= (uint32_t)qw_jb2_pixel(reference, x - dx, y - dy) << 7;
    context |= (uint32_t)qw_jb2_pixel(reference, x - dx - 1, y - dy) << 8;
    context |= (uint32_t)qw_jb2_pixel(reference, x - dx, y - dy - 1) << 9;
    return context;
}

static int qw_jb2_refine_reference_uniform(const QwJb2Bitmap *reference,
                                           long x, long y, int *value) {
    int first = qw_jb2_pixel(reference, x - 1, y - 1);
    long row;
    long column;
    for (row = -1; row <= 1; row++) {
        for (column = -1; column <= 1; column++) {
            if (qw_jb2_pixel(reference, x + column, y + row) != first) {
                return 0;
            }
        }
    }
    *value = first;
    return 1;
}

static int32_t qw_jb2_refine_floor_half(int32_t value) {
    return value >= 0 ? value / 2 : -((-value + 1) / 2);
}

static int qw_jb2_decode_refinement(QwJb2MqDecoder *mq,
                                    QwJb2Context *contexts,
                                    const QwJb2Bitmap *reference, int32_t dx,
                                    int32_t dy, int template_id,
                                    const int at[4], int tpgron,
                                    QwJb2Bitmap *out) {
    uint32_t y;
    int ltp = 0;
    if (template_id != 0 && template_id != 1) {
        return 0;
    }
    memset(out->bits, 0, out->stride * out->height);
    for (y = 0; y < out->height; y++) {
        if (tpgron) {
            int sltp = qw_jb2_mq_decode(mq, &contexts[template_id ? 0x40 : 0x100]);
            ltp ^= sltp;
        }
        {
            uint32_t x;
            for (x = 0; x < out->width; x++) {
                int implicit_value = 0;
                if (ltp && tpgron &&
                    qw_jb2_refine_reference_uniform(
                        reference, (long)x - dx, (long)y - dy,
                        &implicit_value)) {
                    if (implicit_value) {
                        out->bits[(size_t)y * out->stride + (size_t)x / 8u] |=
                            (uint8_t)(0x80u >> (x & 7u));
                    }
                    continue;
                }
                {
                    uint32_t context = qw_jb2_refine_context(
                        out, reference, (long)x, (long)y, dx, dy,
                        template_id, at);
                    int bit = qw_jb2_mq_decode(mq, &contexts[context]);
                    if (bit) {
                        out->bits[(size_t)y * out->stride + (size_t)x / 8u] |=
                            (uint8_t)(0x80u >> (x & 7u));
                    }
                }
            }
        }
    }
    return 1;
}
