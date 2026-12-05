/* --------------------------------------------------------------- text region */

static void qw_jb2_combine_bits(uint8_t *target, size_t target_stride,
                                uint32_t target_width, uint32_t target_height,
                                const QwJb2Bitmap *source, int x0, int y0,
                                int op) {
    int sx;
    int sy;
    for (sy = 0; sy < (int)source->height; sy++) {
        int ty = y0 + sy;
        if (ty < 0 || (uint32_t)ty >= target_height) {
            continue;
        }
        for (sx = 0; sx < (int)source->width; sx++) {
            int tx = x0 + sx;
            int bit;
            size_t offset;
            uint8_t mask;
            int current;
            int result;
            if (tx < 0 || (uint32_t)tx >= target_width) {
                continue;
            }
            bit = qw_jb2_pixel(source, sx, sy);
            offset = (size_t)ty * target_stride + (size_t)tx / 8u;
            mask = (uint8_t)(0x80u >> ((unsigned)tx & 7u));
            current = (target[offset] & mask) != 0;
            switch (op) {
            case 0:
                result = current | bit;
                break;
            case 1:
                result = current & bit;
                break;
            case 2:
                result = current ^ bit;
                break;
            case 3:
                result = !(current ^ bit);
                break;
            default:
                result = bit;
                break;
            }
            if (result) {
                target[offset] |= mask;
            } else {
                target[offset] &= (uint8_t)~mask;
            }
        }
    }
}

static int qw_jb2_text_decode_body(QwJb2MqDecoder *mq,
                                   QwJb2Context *gr_contexts,
                                   QwJb2TextCoder *coder,
                                   const QwJb2Bitmap *symbols,
                                   size_t symbol_count, uint32_t region_width,
                                   uint32_t region_height, uint32_t instances,
                                   int log_strips, int refcorner, int transposed,
                                   int combop, int defpixel, int ds_offset,
                                   int sb_refine, int sbrtemplate,
                                   const int sbrat[4], QwJb2Bitmap *region) {
    uint32_t sbstrps = 1u << log_strips;
    unsigned code_length = qw_jb2_text_code_length(symbol_count);
    QwJb2Bitmap refined;
    int32_t stript;
    int32_t firsts = 0;
    int32_t curs = 0;
    uint32_t decoded = 0u;

    memset(&refined, 0, sizeof(refined));
    if (defpixel) {
        memset(region->bits, 0xFF, region->stride * region->height);
    }
    if (instances == 0u) {
        return 1;
    }
    if (symbol_count == 0u || coder->iaid == NULL ||
        code_length > coder->code_length) {
        qw_jb2_bitmap_free(region);
        return 0;
    }
    {
        int32_t dt;
        if (!qw_jb2_int_decode(mq, &coder->iadt, &dt) || dt == QW_JB2_OOB) {
            goto fail;
        }
        stript = -(dt * (int32_t)sbstrps);
    }
    while (decoded < instances) {
        int32_t dt;
        int first = 1;
        if (!qw_jb2_int_decode(mq, &coder->iadt, &dt) || dt == QW_JB2_OOB) {
            goto fail;
        }
        stript += dt * (int32_t)sbstrps;
        for (;;) {
            int32_t curt;
            int32_t ti;
            uint32_t idi;
            const QwJb2Bitmap *symbol;
            const QwJb2Bitmap *display;
            int wi;
            int hi;
            int si;
            int left;
            int top;
            if (decoded >= instances) {
                break;
            }
            if (first) {
                int32_t dfs;
                if (!qw_jb2_int_decode(mq, &coder->iafs, &dfs) ||
                    dfs == QW_JB2_OOB) {
                    goto fail;
                }
                firsts += dfs;
                curs = firsts;
                first = 0;

            } else {
                int32_t ids;
                if (!qw_jb2_int_decode(mq, &coder->iads, &ids) ||
                    ids == QW_JB2_OOB) {
                    break;
                }
                curs += ids + ds_offset;
            }
            if (sbstrps == 1u) {
                curt = 0;
            } else if (!qw_jb2_int_decode(mq, &coder->iait, &curt) ||
                       curt == QW_JB2_OOB) {
                goto fail;
            }
            ti = stript + curt;
            if (!qw_jb2_iaid_decode(mq, coder->iaid, code_length, &idi) ||
                idi >= symbol_count) {
                goto fail;
            }
            symbol = &symbols[idi];
            display = symbol;
            wi = (int)symbol->width;
            hi = (int)symbol->height;
            if (sb_refine) {
                int32_t ri;
                if (!qw_jb2_int_decode(mq, &coder->iari, &ri) ||
                    ri == QW_JB2_OOB || (ri != 0 && ri != 1) ||
                    gr_contexts == NULL) {
                    goto fail;
                }
                if (ri != 0) {
                    int32_t rdw;
                    int32_t rdh;
                    int32_t rdx;
                    int32_t rdy;
                    int64_t rw;
                    int64_t rh;
                    if (!qw_jb2_int_decode(mq, &coder->iardw, &rdw) ||
                        !qw_jb2_int_decode(mq, &coder->iardh, &rdh) ||
                        !qw_jb2_int_decode(mq, &coder->iardx, &rdx) ||
                        !qw_jb2_int_decode(mq, &coder->iardy, &rdy) ||
                        rdw == QW_JB2_OOB || rdh == QW_JB2_OOB ||
                        rdx == QW_JB2_OOB || rdy == QW_JB2_OOB) {
                        goto fail;
                    }
                    rw = (int64_t)wi + rdw;
                    rh = (int64_t)hi + rdh;
                    if (rw <= 0 || rh <= 0 || rw > 1048576 ||
                        rh > 1048576) {
                        goto fail;
                    }
                    if (!qw_jb2_bitmap_alloc(&refined, (uint32_t)rw,
                                             (uint32_t)rh) ||
                        !qw_jb2_decode_refinement(
                            mq, gr_contexts, symbol,
                            qw_jb2_refine_floor_half(rdw) + rdx,
                            qw_jb2_refine_floor_half(rdh) + rdy, sbrtemplate,
                            sbrat, 0, &refined)) {
                        goto fail;
                    }
                    display = &refined;
                    wi = (int)rw;
                    hi = (int)rh;
                }
            }
            if (transposed) {
                if (refcorner == 0 || refcorner == 2) {
                    curs += hi - 1;
                }
            } else if (refcorner == 2 || refcorner == 3) {
                curs += wi - 1;
            }
            si = curs;
            left = si;
            top = ti;
            if (transposed) {
                left = ti;
                top = si;
                if (refcorner == 3 || refcorner == 2) {
                    left = ti - wi + 1;
                }
                if (refcorner == 0 || refcorner == 2) {
                    top = si - hi + 1;
                }
            } else {
                if (refcorner == 3 || refcorner == 2) {
                    left = si - wi + 1;
                }
                if (refcorner == 0 || refcorner == 2) {
                    top = ti - hi + 1;
                }
            }
#ifdef QW_JB2_DEBUG
            fprintf(stderr,
                    "  inst %u id=%u s=%d t=%d left=%d top=%d w=%d h=%d "
                    "refined=%d\n",
                    decoded, idi, si, ti, left, top, wi, hi,
                    display == &refined);
#endif
            qw_jb2_combine_bits(region->bits, region->stride, region_width,
                                region_height, display, left, top, combop);
            qw_jb2_bitmap_free(&refined);
            if (transposed) {
                if (refcorner == 1 || refcorner == 3) {
                    curs += hi - 1;
                }
            } else if (refcorner == 0 || refcorner == 1) {
                curs += wi - 1;
            }
            decoded++;
        }
    }
    return 1;
fail:
    qw_jb2_bitmap_free(&refined);
    qw_jb2_bitmap_free(region);
    return 0;
}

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
    QwJb2Bitmap *region) {
    uint32_t sbstrps = 1u << log_strips;
    int32_t stript;
    int32_t firsts = 0;
    int32_t curs = 0;
    uint32_t decoded = 0u;

    if (defpixel) {
        memset(region->bits, 0xFF, region->stride * region->height);
    }
    if (instances == 0u) {
        return 1;
    }
    if (symbol_count == 0u ||
        (symbol_table == NULL && uniform_id_len <= 0)) {
        qw_jb2_bitmap_free(region);
        return 0;
    }
    {
        int32_t dt_value;
        int status = qw_jb2_huff_get(reader, dt, &dt_value);
        if (status != 1) {
            qw_jb2_bitmap_free(region);
            return 0;
        }
        stript = -(dt_value * (int32_t)sbstrps);
#ifdef QW_JB2_DEBUG
        fprintf(stderr, "huff body init dt=%d bit=%zu\n", dt_value, reader->bit);
#endif
    }
    while (decoded < instances) {
        int32_t dt_value;
        int first = 1;
        if (qw_jb2_huff_get(reader, dt, &dt_value) != 1) {
            qw_jb2_bitmap_free(region);
            return 0;
        }
        stript += dt_value * (int32_t)sbstrps;
#ifdef QW_JB2_DEBUG
        fprintf(stderr, "huff body strip dt=%d bit=%zu\n", dt_value, reader->bit);
#endif
        for (;;) {
            int32_t curt;
            int32_t ti;
            uint32_t idi;
            const QwJb2Bitmap *symbol;
            int wi;
            int hi;
            int si;
            int left;
            int top;
            int status;
            if (decoded >= instances) {
                int32_t probe;
                status = qw_jb2_huff_get(reader, ds, &probe);
                if (status == 2) {
                    break;
                }
                qw_jb2_bitmap_free(region);
                return 0;
            }
            if (first) {
                int32_t dfs;
                if (qw_jb2_huff_get(reader, fs, &dfs) != 1) {
                    qw_jb2_bitmap_free(region);
                    return 0;
                }
                firsts += dfs;
                curs = firsts;
                first = 0;
#ifdef QW_JB2_DEBUG
                fprintf(stderr, "huff body DFS=%d bit=%zu\n", dfs, reader->bit);
#endif
            } else {
                int32_t ids;
                status = qw_jb2_huff_get(reader, ds, &ids);
                if (status == 2) {
                    break;
                }
                if (status != 1) {
                    qw_jb2_bitmap_free(region);
                    return 0;
                }
                curs += ids + ds_offset;
#ifdef QW_JB2_DEBUG
                fprintf(stderr, "huff body IADS=%d bit=%zu\n", ids, reader->bit);
#endif
            }
            if (sbstrps == 1u) {
                curt = 0;
            } else {
                curt = (int32_t)qw_jb2_bits(reader, log_strips);
                if (reader->error) {
                    qw_jb2_bitmap_free(region);
                    return 0;
                }
            }
            ti = stript + curt;
            {
                int32_t id_value;
                if (uniform_id_len > 0) {
                    id_value = (int32_t)qw_jb2_bits(reader, uniform_id_len);
                    status = reader->error ? 0 : 1;
                } else {
                    status = qw_jb2_huff_get(reader, symbol_table,
                                             &id_value);
                }
                if (status != 1 || id_value < 0 ||
                    (uint32_t)id_value >= symbol_count) {
#ifdef QW_JB2_DEBUG
                    fprintf(stderr, "huff body ID fail status=%d id=%d count=%zu uniform=%d bit=%zu err=%d\n", status, id_value, symbol_count, uniform_id_len, reader->bit, reader->error);
#endif
                    qw_jb2_bitmap_free(region);
                    return 0;
                }
                idi = (uint32_t)id_value;
#ifdef QW_JB2_DEBUG
                fprintf(stderr, "huff body ID=%u bit=%zu\n", idi, reader->bit);
#endif
            }
            symbol = &symbols[idi];
            {
                const QwJb2Bitmap *display = symbol;
                QwJb2Bitmap refined;
                memset(&refined, 0, sizeof(refined));
                wi = (int)symbol->width;
                hi = (int)symbol->height;
                if (sb_refine) {
                    int ri = (int)qw_jb2_bits(reader, 1);
#ifdef QW_JB2_DEBUG
                    fprintf(stderr, "huff body RI=%d bit=%zu\n", ri, reader->bit);
#endif
                    if (reader->error || gr_contexts == NULL) {
                        qw_jb2_bitmap_free(region);
                        return 0;
                    }
                    if (ri) {
                        int32_t rdw;
                        int32_t rdh;
                        int32_t rdx;
                        int32_t rdy;
                        int32_t bmsize_value;
                        int64_t rw;
                        int64_t rh;
                        size_t byte_pos;
                        QwJb2MqDecoder refine_mq;
                        if (qw_jb2_huff_get(reader, rdw_table, &rdw) != 1 ||
                            qw_jb2_huff_get(reader, rdh_table, &rdh) != 1 ||
                            qw_jb2_huff_get(reader, rdx_table, &rdx) != 1 ||
                            qw_jb2_huff_get(reader, rdy_table, &rdy) != 1 ||
                            qw_jb2_huff_get(reader, rsize_table,
                                            &bmsize_value) != 1 ||
                            bmsize_value < 0) {
                            qw_jb2_bitmap_free(region);
                            return 0;
                        }
                        rw = (int64_t)wi + rdw;
                        rh = (int64_t)hi + rdh;
                        if (rw <= 0 || rh <= 0 || rw > 1048576 ||
                            rh > 1048576) {
                            qw_jb2_bitmap_free(region);
                            return 0;
                        }
                        qw_jb2_bits_align(reader);
                        byte_pos = reader->bit >> 3;
                        if (byte_pos + (size_t)bmsize_value > reader->size ||
                            !qw_jb2_bitmap_alloc(&refined, (uint32_t)rw,
                                                 (uint32_t)rh)) {
                            qw_jb2_bitmap_free(region);
                            return 0;
                        }
                        qw_jb2_mq_init(&refine_mq, reader->data + byte_pos,
                                       (size_t)bmsize_value);
                        if (!qw_jb2_decode_refinement(
                                &refine_mq, gr_contexts, symbol,
                                qw_jb2_refine_floor_half(rdw) + rdx,
                                qw_jb2_refine_floor_half(rdh) + rdy,
                                refine_template, sbrat, 0, &refined)) {
                            qw_jb2_bitmap_free(&refined);
                            qw_jb2_bitmap_free(region);
                            return 0;
                        }
                        reader->bit += (size_t)bmsize_value * 8u;
#ifdef QW_JB2_DEBUG
                        fprintf(stderr, "huff body refine done bit=%zu\n", reader->bit);
#endif
                        display = &refined;
                        wi = (int)rw;
                        hi = (int)rh;
                    }
                }
            if (transposed) {
                if (refcorner == 0 || refcorner == 2) {
                    curs += hi - 1;
                }
            } else if (refcorner == 2 || refcorner == 3) {
                curs += wi - 1;
            }
            si = curs;
            left = si;
            top = ti;
            if (transposed) {
                left = ti;
                top = si;
                if (refcorner == 3 || refcorner == 2) {
                    left = ti - wi + 1;
                }
                if (refcorner == 0 || refcorner == 2) {
                    top = si - hi + 1;
                }
            } else {
                if (refcorner == 3 || refcorner == 2) {
                    left = si - wi + 1;
                }
                if (refcorner == 0 || refcorner == 2) {
                    top = ti - hi + 1;
                }
            }
#ifdef QW_JB2_DEBUG
            fprintf(stderr, "text huff inst %u id=%u s=%d t=%d left=%d top=%d w=%d h=%d\n", decoded, idi, si, ti, left, top, wi, hi);
#endif
            qw_jb2_combine_bits(region->bits, region->stride, region_width,
                                region_height, display, left, top, combop);
            qw_jb2_bitmap_free(&refined);
            }
            if (transposed) {
                if (refcorner == 1 || refcorner == 3) {
                    curs += hi - 1;
                }
            } else if (refcorner == 0 || refcorner == 1) {
                curs += wi - 1;
            }
            decoded++;
        }
    }
    return 1;
}

static int qw_jb2_text_symbol_table(QwJb2BitReader *reader, size_t symbol_count,
                                    QwJb2HuffTable *out) {
    QwJb2HuffLine run_lines[35];
    QwJb2HuffLine *sym_lines;
    QwJb2HuffSpec run_spec;
    QwJb2HuffSpec sym_spec;
    QwJb2HuffTable run_table;
    size_t index = 0u;
    int i;

    memset(&run_table, 0, sizeof(run_table));
    for (i = 0; i < 35; i++) {
        run_lines[i].preflen = (uint8_t)qw_jb2_bits(reader, 4);
        run_lines[i].rangelen = 0;
        run_lines[i].rangelow = i;
    }
    run_spec.lines = run_lines;
    run_spec.count = 35;
    run_spec.htoob = 0;
    if (!qw_jb2_huff_build(&run_spec, &run_table)) {
        return 0;
    }
    sym_lines = (QwJb2HuffLine *)calloc(symbol_count ? symbol_count : 1u,
                                        sizeof(QwJb2HuffLine));
    if (sym_lines == NULL) {
        qw_jb2_huff_free(&run_table);
        return 0;
    }
    while (index < symbol_count) {
        int32_t code;
        int32_t length;
        uint32_t run;
        uint32_t r;
        if (qw_jb2_huff_get(reader, &run_table, &code) != 1 ||
            code < 0 || code >= 35) {
            free(sym_lines);
            qw_jb2_huff_free(&run_table);
            return 0;
        }
        if (code < 32) {
            length = code;
            run = 1u;
        } else {
            if (code == 32) {
                if (index == 0u) {
                    free(sym_lines);
                    qw_jb2_huff_free(&run_table);
                    return 0;
                }
                length = sym_lines[index - 1u].preflen;
                run = qw_jb2_bits(reader, 2) + 3u;
            } else if (code == 33) {
                length = 0;
                run = qw_jb2_bits(reader, 3) + 3u;
            } else {
                length = 0;
                run = qw_jb2_bits(reader, 7) + 11u;
            }
            if (reader->error) {
                free(sym_lines);
                qw_jb2_huff_free(&run_table);
                return 0;
            }
        }
        if (index + run > symbol_count) {
            run = (uint32_t)(symbol_count - index);
        }
        for (r = 0u; r < run; r++) {
            sym_lines[index + r].preflen = (uint8_t)length;
            sym_lines[index + r].rangelen = 0;
            sym_lines[index + r].rangelow = (int32_t)(index + r);
        }
        index += run;
    }
    qw_jb2_huff_free(&run_table);
    qw_jb2_bits_align(reader);
    sym_spec.lines = sym_lines;
    sym_spec.count = (int)symbol_count;
    sym_spec.htoob = 0;
    {
        int ok = qw_jb2_huff_build(&sym_spec, out);
        free(sym_lines);
        return ok;
    }
}

static int qw_jb2_decode_text_region(const uint8_t *data, size_t size,
                                     const QwJb2Bitmap *symbols,
                                     size_t symbol_count, QwJb2Bitmap *region) {
    uint32_t region_width;
    uint32_t region_height;
    uint16_t flags;
    int sb_huff;
    int sb_refine;
    int sbrtemplate;
    int log_strips;
    int refcorner;
    int transposed;
    int combop;
    int defpixel;
    int ds_offset;
    int sbrat[4] = {0, 0, 0, 0};
    uint32_t instances;
    size_t pos = 17u;
    int ok = 0;

    if (size < 23u) {
        return 0;
    }
    region_width = qw_jb2_read_u32_be(data + 0u);
    region_height = qw_jb2_read_u32_be(data + 4u);
    if (region_width == 0u || region_height == 0u ||
        region_width > 1048576u || region_height > 1048576u) {
        return 0;
    }
    flags = (uint16_t)(((uint16_t)data[pos] << 8) | data[pos + 1u]);
    pos += 2u;
    sb_huff = flags & 1;
    sb_refine = (flags >> 1) & 1;
    sbrtemplate = (flags >> 15) & 1;
    log_strips = (flags >> 2) & 3;
    refcorner = (flags >> 4) & 3;
    transposed = (flags >> 6) & 1;
    combop = (flags >> 7) & 3;
    defpixel = (flags >> 9) & 1;
    ds_offset = (flags >> 10) & 0x1F;
    if (ds_offset & 0x10) {
        ds_offset -= 32;
    }
    if (sb_huff) {
        QwJb2HuffTable tables[8];
        QwJb2HuffTable symbol_table;
        QwJb2BitReader reader;
        uint16_t hf;
        int i;
        memset(tables, 0, sizeof(tables));
        memset(&symbol_table, 0, sizeof(symbol_table));
        if (sb_refine) {
            return 0;
        }
        if (pos + 6u > size) {
            return 0;
        }
        hf = (uint16_t)(((uint16_t)data[pos] << 8) | data[pos + 1u]);
        pos += 2u;
        instances = qw_jb2_read_u32_be(data + pos);
        pos += 4u;
#ifdef QW_JB2_DEBUG
        fprintf(stderr, "text huff flags=%04x hf=%04x inst=%u syms=%zu pos=%zu\n", flags, hf, instances, symbol_count, pos);
#endif
        if (instances > 4194304u ||
            !qw_jb2_bitmap_alloc(region, region_width, region_height)) {
            return 0;
        }
        {
            static const QwJb2HuffSpec *const specs[8] = {
                &qw_jb2_huff_spec_F, &qw_jb2_huff_spec_G, NULL, NULL,
                NULL, NULL, NULL, NULL};
            (void)specs;
        }
        {
            const QwJb2HuffSpec *spec;
            int select = hf & 3;
            spec = select == 0 ? &qw_jb2_huff_spec_F
                   : select == 1 ? &qw_jb2_huff_spec_G : NULL;
            if (spec == NULL || !qw_jb2_huff_build(spec, &tables[0])) {
                goto huff_fail;
            }
            select = (hf >> 2) & 3;
            spec = select == 0 ? &qw_jb2_huff_spec_H
                   : select == 1 ? &qw_jb2_huff_spec_I
                   : select == 2 ? &qw_jb2_huff_spec_J : NULL;
            if (spec == NULL || !qw_jb2_huff_build(spec, &tables[1])) {
                goto huff_fail;
            }
            select = (hf >> 4) & 3;
            spec = select == 0 ? &qw_jb2_huff_spec_K
                   : select == 1 ? &qw_jb2_huff_spec_L
                   : select == 2 ? &qw_jb2_huff_spec_M : NULL;
            if (spec == NULL || !qw_jb2_huff_build(spec, &tables[2])) {
                goto huff_fail;
            }
        }
        reader.data = data + pos;
        reader.size = size - pos;
        reader.bit = 0u;
        reader.error = 0;
        if (!qw_jb2_text_symbol_table(&reader, symbol_count, &symbol_table)) {
#ifdef QW_JB2_DEBUG
            fprintf(stderr, "text huff symbol table failed bit=%zu err=%d\n", reader.bit, reader.error);
#endif
            goto huff_fail;
        }
#ifdef QW_JB2_DEBUG
        fprintf(stderr, "text huff symbol table ok codes=%d bit=%zu\n", symbol_table.count, reader.bit);
#endif
        ok = qw_jb2_text_decode_body_huff(
            &reader, &tables[0], &tables[1], &tables[2], &symbol_table, 0,
            symbols, symbol_count, region_width, region_height, instances,
            log_strips, refcorner, transposed, combop, defpixel, ds_offset,
            0, 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, region);
huff_fail:
        for (i = 0; i < 8; i++) {
            qw_jb2_huff_free(&tables[i]);
        }
        qw_jb2_huff_free(&symbol_table);
        return ok;
    }
    if (sb_refine && !sbrtemplate) {
        if (pos + 4u > size) {
            return 0;
        }
        sbrat[0] = (int8_t)data[pos + 0u];
        sbrat[1] = (int8_t)data[pos + 1u];
        sbrat[2] = (int8_t)data[pos + 2u];
        sbrat[3] = (int8_t)data[pos + 3u];
        pos += 4u;
    }
    if (pos + 4u > size) {
        return 0;
    }
    instances = qw_jb2_read_u32_be(data + pos);
    pos += 4u;
    if (instances > 4194304u) {
        return 0;
    }
    if (!qw_jb2_bitmap_alloc(region, region_width, region_height)) {
        return 0;
    }
    {
        QwJb2MqDecoder mq;
        QwJb2Context *gr_contexts = NULL;
        QwJb2TextCoder coder;
        memset(&coder, 0, sizeof(coder));
        if (!qw_jb2_text_coder_init(&coder,
                                    qw_jb2_text_code_length(symbol_count))) {
            qw_jb2_bitmap_free(region);
            return 0;
        }
        if (sb_refine) {
            gr_contexts = (QwJb2Context *)calloc(QW_JB2_REFINE_CONTEXTS,
                                                 sizeof(QwJb2Context));
            if (gr_contexts == NULL) {
                qw_jb2_text_coder_free(&coder);
                qw_jb2_bitmap_free(region);
                return 0;
            }
        }
        qw_jb2_mq_init(&mq, data + pos, size - pos);
        ok = qw_jb2_text_decode_body(
            &mq, gr_contexts, &coder, symbols, symbol_count, region_width,
            region_height, instances, log_strips, refcorner, transposed,
            combop, defpixel, ds_offset, sb_refine, sbrtemplate, sbrat,
            region);
        free(gr_contexts);
        qw_jb2_text_coder_free(&coder);
    }
    return ok;
}
