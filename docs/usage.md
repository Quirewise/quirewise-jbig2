# Using quirewise-jbig2

## Add it to a CMake project

```cmake
find_package(QuirewiseJbig2 0.9 CONFIG REQUIRED)
target_link_libraries(my_tool PRIVATE Quirewise::Jbig2)
```

Building from source as a subdirectory works the same way:

```cmake
add_subdirectory(third_party/quirewise-jbig2)
target_link_libraries(my_tool PRIVATE Quirewise::Jbig2)
```

## Decode a page

```c
#include "quirewise/jbig2/jbig2.h"
#include <stdio.h>
#include <stdlib.h>

int decode_file(const unsigned char *data, size_t size, unsigned char **out,
                size_t *out_size)
{
    uint32_t width = 0, height = 0;
    size_t stride, raster;

    if (!qwjbig2_probe(data, size, &width, &height)) return 0;
    stride = qwjbig2_row_bytes(width);
    raster = stride * (size_t)height;
    *out = (unsigned char *)malloc(raster);
    if (*out == NULL) return 0;
    if (!qwjbig2_decode(data, size, width, height, *out, raster,
                        NULL, NULL)) {
        free(*out);
        *out = NULL;
        return 0;
    }
    *out_size = raster;
    return 1;
}
```

## Encode a page

```c
size_t bound = qwjbig2_encode_bound(width, height);
unsigned char *buffer = malloc(bound);
size_t written = 0;
if (!qwjbig2_encode(bits, qwjbig2_row_bytes(width) * height, width, height,
                    buffer, bound, &written)) {
    /* the bitmap was rejected (bad size or capacity) */
}
```

The produced stream is a complete single-page embedded JBIG2 stream, suitable
for a PDF `/JBIG2Decode` image XObject.

## Errors

Every function returns `1` on success and `0` on failure; there is no error
object and no global state, so the library is safe to call from multiple
threads on independent buffers. Treat `0` as "reject this stream" rather than
"try again": the decoder returns `0` for truncated input, unsupported segments
and capacity mismatches alike.

## Size guidance

- Symbol- and text-coded streams dominate scanned documents; the decoder keeps
  a symbol dictionary per referenced segment and frees it at end of page.
- A region larger than 64 MiB decoded, or a dimension above 2^31-1, is refused
  before allocation.
- `qwjbig2_decode` needs the whole page bitmap in the caller's buffer; it does
  not allocate the output itself.
