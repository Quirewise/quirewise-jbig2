# Security policy

## Supported versions

| Version | Supported |
|---|---|
| 0.9.x | yes |

## Reporting a vulnerability

Report suspected memory-safety or denial-of-service issues privately to the
maintainers (open a GitHub security advisory on this repository, or email the
address listed in the organisation profile). Please do not open a public issue
before a fix is available.

Include the smallest input that reproduces the problem, the build flags, and
the platform. JBIG2 streams that trigger a crash, an out-of-bounds write or an
unbounded allocation are all in scope.

## Design notes

- The decoder never trusts stream fields: every offset, length and dimension is
  bounds-checked against the input size and against the caller's output
  capacity.
- Generic and halftone regions are limited to 64 MiB of decoded bitmap per
  region and 2^31-1 pixels per dimension; exceeding either makes the call fail
  with `0` rather than allocate.
- Anything the implementation does not understand returns `0`; it never emits a
  partially rendered page as success.
- The build links only the C standard library.
