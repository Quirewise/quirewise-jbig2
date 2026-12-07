# Test data provenance

This directory holds the fixtures for `quirewise_jbig2_test`,
`quirewise_jbig2_fuzz_smoke` and `quirewise_jbig2_tool`. They are test inputs
only; nothing here is installed, exported or shipped in the release packages.

## `jbig2/bench-*.jb2`

Reduced fixtures derived from the **jbig2-bench** test set (the SerenityOS
ITU-T T.88 effort) and from the **UBC Power JBIG2** test set during v0.8
development; the derivation and the per-stream evidence are recorded in
`docs/plan/v0.8/ADR-0016-JBIG2.md` of the Quirewise workspace.

Each fixture was re-encoded as a small standalone `.jb2` stream that exercises
one feature, and all of them decode to the **same** synthetic 399x400 bilevel
bitmap. The test therefore stores no bitmap: it generates that bitmap with
`paint_pattern()` and asserts its FNV-1a 64 hash
(`0xa559fc277eb2f538` over 50 x 400 packed rows).

| Fixture | Feature exercised |
|---|---|
| `bench-baseline` | generic region, template 0, MQ |
| `bench-template1` / `-2` / `-3` | generic region templates 1-3 |
| `bench-customat` | custom adaptive template |
| `bench-tpgdon` | typical prediction (TPGDON) |
| `bench-striped` | striped page of initially unknown height |
| `bench-unknown-length` | final segment with unknown length |
| `bench-globals` | file-level global segments |
| `bench-symbol-imports` / `-manyrefs` / `-empty` | symbol dictionary imports and reuse |
| `bench-text-composite` / `-transpose` | text regions, reference corners |
| `bench-symbol-refine` / `bench-refine` / `-symbolrefineone` / `-symbolrefineseveral` | refinement regions |
| `bench-symhuff-texthuff` / `-runcodes` | Huffman symbol dictionaries and text regions |
| `bench-symhuffrefineone` / `-symhuffrefineseveral` | Huffman plus refinement |
| `bench-halftone` | halftone region with a pattern dictionary |

These files were already published as part of the public `quirewise-base`
package before this repository was extracted, so the extraction adds no new
redistribution surface. The upstream licence of the two conformance test sets
should be confirmed before this corpus is redistributed outside the Quirewise
repositories.

## `jbig2/symbol-dict.jb2`, `jbig2/symbol-dict.pbm`

A symbol-dictionary stream produced by the Quirewise encoder plus its expected
raster, written by the test tooling. Synthetic content.

## `jbig2/file-header.jb2`, `jbig2/file-header.pbm`

A stream carrying the 8-byte JBIG2 file header, plus its expected raster.
Synthetic content.

No third-party imagery is used.

## Vendored MMR code

`src/internal/mmr.*` is not test data but is recorded here for completeness: it
is the Group 4 decode/encode subset of **quirewise-ccitt 0.9.0**
(https://github.com/Quirewise/quirewise-ccitt), vendored so this repository
stays a zero-dependency single-format package. The Group 3 paths are not
carried. Re-sync by hand when that codec's Group 4 code changes.
