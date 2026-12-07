# Changelog

All notable changes to this project are documented here. The format follows
Keep a Changelog and the project adheres to Semantic Versioning.

## [Unreleased]

## [0.9.0] - 2026-12-05

First release as a standalone repository; extracted from `quirewise-base`.

### Added

- Public C API in the `qwjbig2_` namespace: `qwjbig2_abi_version`,
  `qwjbig2_row_bytes`, `qwjbig2_probe`, `qwjbig2_encode_bound`,
  `qwjbig2_encode`, `qwjbig2_decode`.
- `qwjbig2_probe`, which reports the page dimensions without decoding, and
  handles the 8-byte JBIG2 file header in both sequential and random-access
  organisation.
- `jbig2` command line tool (`info`, `decode`, `encode`) with PBM I/O.
- CMake package config (`find_package(QuirewiseJbig2)`) and install rules.
- Robustness suite that truncates every fixture at every byte offset and
  mutates them randomly, with output canaries.
- Command line end-to-end test.
- Fixture provenance notes.

### Changed

- The ITU-T T.6 (MMR) fallback needed by generic regions with `MMR = 1` is
  compiled in privately (`src/internal/`) instead of depending on
  `quirewise-base`; only the Group 4 decode and the Group 4 encode used by the
  fixtures are kept.
- The public header now documents the implemented segment coverage (the old
  in-tree comment still claimed Huffman, halftone and random access were
  unsupported).
- The code compiles warning-free with `-Wall -Wextra -Wpedantic -Wshadow
  -Wstrict-prototypes -Wmissing-prototypes`.

### Fixed

- `qwjbig2_probe` tolerates streams whose page information is not the first
  segment, and random-access files whose bodies follow the header block.
