# Quirewise JBIG2

A standalone **ITU-T T.88 (JBIG2)** bilevel image codec in ISO C11, with
**zero dependencies** and a small C ABI.

This repository is the first codec extracted from the
[Quirewise](https://github.com/Quirewise) workspace. It carries its own build,
test corpus, robustness suite, command line tool and release pipeline, so it can
be versioned, shipped and embedded on its own.

## Why it exists

The commonly available JBIG2 decoders are either part of a very large stack
(MuPDF, Ghostscript) or licensed in a way that is hard to ship inside a closed
product (MuPDF is AGPL-3.0 or a commercial licence). This implementation is
Apache-2.0, has no third-party code in the build, and fails cleanly on anything it
does not understand.

## Scope

Decoding (embedded and sequential streams, plus the 8-byte file header and
random-access reordering):

| Segment | Support |
|---|---|
| Page information | striped pages of unknown height, default pixel, OR/AND/XOR/XNOR/REPLACE |
| Symbol dictionary | arithmetic and Huffman, imports from referred dictionaries, retained contexts |
| Text region | arithmetic and Huffman, four reference corners including transposed, refinement-coded instances |
| Pattern dictionary / halftone region | yes |
| Generic region | templates 0-3, custom adaptive templates, TPGDON, MMR |
| Refinement region | intermediate and immediate, with auxiliary buffers |
| End markers, profiles, extension segments | yes |

Encoding is deliberately small: one page, one immediate generic region coded
with the MQ arithmetic coder (template 0), producing a complete single-page
embedded stream.

Anything outside that surface returns `0` instead of rendering garbage.

## Future extensions (not implemented)

The capability table above is the supported surface; the following standard
features remain on the extension list and must not be reported as supported:

- Encoder: only one page with one immediate generic region (MQ, template 0,
  OR combination) is encoded. Symbol/text/pattern/refinement/halftone
  encoding, MMR encoding, striped or unknown-height output, random-access
  output and multi-page streams are not implemented.
- Decoder: segment types, region modes or context features outside the table
  above are rejected with a format error instead of being guessed. That
  includes unsupported template/AT forms, unsupported segment combinations and
  malformed streams. Decoded output is always lossless bilevel.
- Lossy coding, colour/multi-component extensions and unknown-height pages
  without striped-page information are not implemented.

These limits are unchanged by the source split into `jbig2.c`, `jbig2_mq.c`,
`jbig2_generic.c`, `jbig2_stream.c` and `jbig2_decode.c`.

## API

```c
#include "quirewise/jbig2/jbig2.h"

uint32_t w = 0, h = 0;
qwjbig2_probe(data, size, &w, &h);          /* page dimensions only */

size_t stride = qwjbig2_row_bytes(w);
qwjbig2_decode(data, size, w, h, out, stride * h, NULL, NULL);

size_t bound = qwjbig2_encode_bound(w, h);
qwjbig2_encode(bits, stride * h, w, h, out, bound, &out_size);
```

Bitmaps are packed one bit per pixel, MSB first, `1` = black ink, rows padded
to a byte boundary.

The ABI is versioned through `QUIREWISE_JBIG2_ABI_VERSION` /
`qwjbig2_abi_version()`.

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

No dependency needs to be fetched, installed or linked.

## Command line tool

```sh
jbig2 info   scan.jb2            # prints "<width> <height>"
jbig2 decode scan.jb2 scan.pbm
jbig2 encode scan.pbm scan.jb2
jbig2 --version
```

Exit codes: `0` ok, `2` usage, `4` format, `5` io, `6` resource.

## Tests

| Suite | What it proves |
|---|---|
| `quirewise_jbig2_test` | encode/decode round trips, malformed input rejection, 22 conformance-style fixtures (templates, TPGDON, striping, symbol imports, refinement, Huffman, halftone, globals) all decoding to one known bitmap hash |
| `quirewise_jbig2_fuzz_smoke` | every truncation point and random byte mutations never crash and never write past the caller's buffer (canary check) |
| `quirewise_jbig2_tool` | the CLI probes, decodes, re-encodes and round trips pixel-exactly |

## Licence

Apache-2.0. See [LICENSE](LICENSE) and [SECURITY.md](SECURITY.md).

Part of the Quirewise codec family.
