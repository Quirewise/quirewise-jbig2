/* -------------------------------------------------------------- Huffman (Annex B) */

typedef struct {
    uint8_t preflen;
    uint8_t rangelen;
    int32_t rangelow;
} QwJb2HuffLine;

typedef struct {
    const QwJb2HuffLine *lines;
    int count;
    int htoob;
} QwJb2HuffSpec;

typedef struct {
    int preflen;
    uint32_t code;
    int rangelen;
    int32_t rangelow;
    int is_low;
    int is_oob;
} QwJb2HuffCode;

typedef struct {
    QwJb2HuffCode *codes;
    int count;
} QwJb2HuffTable;

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t bit;
    int error;
} QwJb2BitReader;

static uint32_t qw_jb2_bits(QwJb2BitReader *reader, int n) {
    uint32_t value = 0u;
    while (n-- > 0) {
        size_t byte;
        if (reader->bit >= reader->size * 8u) {
            reader->error = 1;
            return 0u;
        }
        byte = reader->bit >> 3;
        value = (value << 1) |
                ((reader->data[byte] >> (7u - (reader->bit & 7u))) & 1u);
        reader->bit++;
    }
    return value;
}

static void qw_jb2_bits_align(QwJb2BitReader *reader) {
    reader->bit = (reader->bit + 7u) & ~(size_t)7u;
}

static int qw_jb2_huff_build(const QwJb2HuffSpec *spec, QwJb2HuffTable *out) {
    int len_count[33];
    int len_max = 0;
    int len;
    int i;
    uint32_t first = 0u;
    int low_index;
    int oob_index;
    memset(out, 0, sizeof(*out));
    memset(len_count, 0, sizeof(len_count));
    if (spec->count <= 0 || spec->count > 65535) {
        return 0;
    }
    out->codes = (QwJb2HuffCode *)calloc((size_t)spec->count,
                                         sizeof(QwJb2HuffCode));
    if (out->codes == NULL) {
        return 0;
    }
    for (i = 0; i < spec->count; i++) {
        int plen = spec->lines[i].preflen;
        if (plen > 32) {
            return 0;
        }
        len_count[plen]++;
        if (plen > len_max) {
            len_max = plen;
        }
    }
    len_count[0] = 0;
    low_index = spec->count - (spec->htoob ? 3 : 2);
    oob_index = spec->htoob ? spec->count - 1 : -1;
    for (len = 1; len <= len_max; len++) {
        uint32_t cur;
        first = (first + (uint32_t)len_count[len - 1]) << 1;
        cur = first;
        for (i = 0; i < spec->count; i++) {
            if (spec->lines[i].preflen != len) {
                continue;
            }
            if (cur >= (1u << len) || out->count >= spec->count) {
                free(out->codes);
                out->codes = NULL;
                return 0;
            }
            out->codes[out->count].preflen = len;
            out->codes[out->count].code = cur;
            out->codes[out->count].rangelen = spec->lines[i].rangelen;
            out->codes[out->count].rangelow = spec->lines[i].rangelow;
            out->codes[out->count].is_low = i == low_index;
            out->codes[out->count].is_oob = i == oob_index;
            out->count++;
            cur++;
        }
    }
    return out->count > 0;
}

static void qw_jb2_huff_free(QwJb2HuffTable *table) {
    free(table->codes);
    table->codes = NULL;
    table->count = 0;
}

/* Returns 1 with a value, 2 for an out-of-band value, 0 on error. */
static int qw_jb2_huff_get(QwJb2BitReader *reader,
                           const QwJb2HuffTable *table, int32_t *value) {
    uint32_t code = 0u;
    int len = 0;
    for (;;) {
        int i;
        code = (code << 1) | qw_jb2_bits(reader, 1);
        len++;
        for (i = 0; i < table->count; i++) {
            if (table->codes[i].preflen != len ||
                table->codes[i].code != code) {
                continue;
            }
            {
                int64_t result = table->codes[i].rangelow;
                if (table->codes[i].rangelen > 0) {
                    uint32_t offset = qw_jb2_bits(reader,
                                                  table->codes[i].rangelen);
                    if (reader->error) {
                        return 0;
                    }
                    if (table->codes[i].is_low) {
                        result -= (int64_t)offset;
                    } else {
                        result += (int64_t)offset;
                    }
                }
                if (result > 2147483647LL) {
                    result = 2147483647LL;
                } else if (result < -2147483648LL) {
                    result = -2147483648LL;
                }
                *value = (int32_t)result;
                return table->codes[i].is_oob ? 2 : 1;
            }
        }
        if (len >= 32 || reader->error) {
            return 0;
        }
    }
}

/* Standard tables A..O (ITU-T T.88 Annex B.5). */

static const QwJb2HuffLine qw_jb2_huff_A[] = {
    {1, 4, 0},
    {2, 8, 16},
    {3, 16, 272},
    {0, 32, -1},
    {3, 32, 65808},
};

static const QwJb2HuffLine qw_jb2_huff_B[] = {
    {1, 0, 0},
    {2, 0, 1},
    {3, 0, 2},
    {4, 3, 3},
    {5, 6, 11},
    {0, 32, -1},
    {6, 32, 75},
    {6, 0, 0},
};

static const QwJb2HuffLine qw_jb2_huff_C[] = {
    {8, 8, -256},
    {1, 0, 0},
    {2, 0, 1},
    {3, 0, 2},
    {4, 3, 3},
    {5, 6, 11},
    {8, 32, -257},
    {7, 32, 75},
    {6, 0, 0},
};

static const QwJb2HuffLine qw_jb2_huff_D[] = {
    {1, 0, 1},
    {2, 0, 2},
    {3, 0, 3},
    {4, 3, 4},
    {5, 6, 12},
    {0, 32, -1},
    {5, 32, 76},
};

static const QwJb2HuffLine qw_jb2_huff_E[] = {
    {7, 8, -255},
    {1, 0, 1},
    {2, 0, 2},
    {3, 0, 3},
    {4, 3, 4},
    {5, 6, 12},
    {7, 32, -256},
    {6, 32, 76},
};

static const QwJb2HuffLine qw_jb2_huff_F[] = {
    {5, 10, -2048},
    {4, 9, -1024},
    {4, 8, -512},
    {4, 7, -256},
    {5, 6, -128},
    {5, 5, -64},
    {4, 5, -32},
    {2, 7, 0},
    {3, 7, 128},
    {3, 8, 256},
    {4, 9, 512},
    {4, 10, 1024},
    {6, 32, -2049},
    {6, 32, 2048},
};

static const QwJb2HuffLine qw_jb2_huff_G[] = {
    {4, 9, -1024},
    {3, 8, -512},
    {4, 7, -256},
    {5, 6, -128},
    {5, 5, -64},
    {4, 5, -32},
    {4, 5, 0},
    {5, 5, 32},
    {5, 6, 64},
    {4, 7, 128},
    {3, 8, 256},
    {3, 9, 512},
    {3, 10, 1024},
    {5, 32, -1025},
    {5, 32, 2048},
};

static const QwJb2HuffLine qw_jb2_huff_H[] = {
    {8, 3, -15},
    {9, 1, -7},
    {8, 1, -5},
    {9, 0, -3},
    {7, 0, -2},
    {4, 0, -1},
    {2, 1, 0},
    {5, 0, 2},
    {6, 0, 3},
    {3, 4, 4},
    {6, 1, 20},
    {4, 4, 22},
    {4, 5, 38},
    {5, 6, 70},
    {5, 7, 134},
    {6, 7, 262},
    {7, 8, 390},
    {6, 10, 646},
    {9, 32, -16},
    {9, 32, 1670},
    {2, 0, 0},
};

static const QwJb2HuffLine qw_jb2_huff_I[] = {
    {8, 4, -31},
    {9, 2, -15},
    {8, 2, -11},
    {9, 1, -7},
    {7, 1, -5},
    {4, 1, -3},
    {3, 1, -1},
    {3, 1, 1},
    {5, 1, 3},
    {6, 1, 5},
    {3, 5, 7},
    {6, 2, 39},
    {4, 5, 43},
    {4, 6, 75},
    {5, 7, 139},
    {5, 8, 267},
    {6, 8, 523},
    {7, 9, 779},
    {6, 11, 1291},
    {9, 32, -32},
    {9, 32, 3339},
    {2, 0, 0},
};

static const QwJb2HuffLine qw_jb2_huff_J[] = {
    {7, 4, -21},
    {8, 0, -5},
    {7, 0, -4},
    {5, 0, -3},
    {2, 2, -2},
    {5, 0, 2},
    {6, 0, 3},
    {7, 0, 4},
    {8, 0, 5},
    {2, 6, 6},
    {5, 5, 70},
    {6, 5, 102},
    {6, 6, 134},
    {6, 7, 198},
    {6, 8, 326},
    {6, 9, 582},
    {6, 10, 1094},
    {7, 11, 2118},
    {8, 32, -22},
    {8, 32, 4166},
    {2, 0, 0},
};

static const QwJb2HuffLine qw_jb2_huff_K[] = {
    {1, 0, 1},
    {2, 1, 2},
    {4, 0, 4},
    {4, 1, 5},
    {5, 1, 7},
    {5, 2, 9},
    {6, 2, 13},
    {7, 2, 17},
    {7, 3, 21},
    {7, 4, 29},
    {7, 5, 45},
    {7, 6, 77},
    {0, 32, -1},
    {7, 32, 141},
};

static const QwJb2HuffLine qw_jb2_huff_L[] = {
    {1, 0, 1},
    {2, 0, 2},
    {3, 1, 3},
    {5, 0, 5},
    {5, 1, 6},
    {6, 1, 8},
    {7, 0, 10},
    {7, 1, 11},
    {7, 2, 13},
    {7, 3, 17},
    {7, 4, 25},
    {8, 5, 41},
    {8, 32, 73},
    {0, 32, -1},
    {0, 32, 0},
};

static const QwJb2HuffLine qw_jb2_huff_M[] = {
    {1, 0, 1},
    {3, 0, 2},
    {4, 0, 3},
    {5, 0, 4},
    {4, 1, 5},
    {3, 3, 7},
    {6, 1, 15},
    {6, 2, 17},
    {6, 3, 21},
    {6, 4, 29},
    {6, 5, 45},
    {7, 6, 77},
    {0, 32, -1},
    {7, 32, 141},
};

static const QwJb2HuffLine qw_jb2_huff_N[] = {
    {3, 0, -2},
    {3, 0, -1},
    {1, 0, 0},
    {3, 0, 1},
    {3, 0, 2},
    {0, 32, -1},
    {0, 32, 3},
};

static const QwJb2HuffLine qw_jb2_huff_O[] = {
    {7, 4, -24},
    {6, 2, -8},
    {5, 1, -4},
    {4, 0, -2},
    {3, 0, -1},
    {1, 0, 0},
    {3, 0, 1},
    {4, 0, 2},
    {5, 1, 3},
    {6, 2, 5},
    {7, 4, 9},
    {7, 32, -25},
    {7, 32, 25},
};


static const QwJb2HuffSpec qw_jb2_huff_spec_A = {qw_jb2_huff_A, 5, 0};
static const QwJb2HuffSpec qw_jb2_huff_spec_B = {qw_jb2_huff_B, 8, 1};
static const QwJb2HuffSpec qw_jb2_huff_spec_C = {qw_jb2_huff_C, 9, 1};
static const QwJb2HuffSpec qw_jb2_huff_spec_D = {qw_jb2_huff_D, 7, 0};
static const QwJb2HuffSpec qw_jb2_huff_spec_E = {qw_jb2_huff_E, 8, 0};
static const QwJb2HuffSpec qw_jb2_huff_spec_F = {qw_jb2_huff_F, 14, 0};
static const QwJb2HuffSpec qw_jb2_huff_spec_G = {qw_jb2_huff_G, 15, 0};
static const QwJb2HuffSpec qw_jb2_huff_spec_H = {qw_jb2_huff_H, 21, 1};
static const QwJb2HuffSpec qw_jb2_huff_spec_I = {qw_jb2_huff_I, 22, 1};
static const QwJb2HuffSpec qw_jb2_huff_spec_J = {qw_jb2_huff_J, 21, 1};
static const QwJb2HuffSpec qw_jb2_huff_spec_K = {qw_jb2_huff_K, 14, 0};
static const QwJb2HuffSpec qw_jb2_huff_spec_L = {qw_jb2_huff_L, 15, 0};
static const QwJb2HuffSpec qw_jb2_huff_spec_M = {qw_jb2_huff_M, 14, 0};
static const QwJb2HuffSpec qw_jb2_huff_spec_N = {qw_jb2_huff_N, 7, 0};
static const QwJb2HuffSpec qw_jb2_huff_spec_O = {qw_jb2_huff_O, 13, 0};
