# zlib

Amalgamation of [zlib](https://github.com/madler/zlib). The version is in `versions.txt`.

zlib reads and writes the gzip format: the `gz*` file functions, and `deflate`/`inflate` with `windowBits` of `15 + 16`. That is why this repo has no separate amalgamation of GNU gzip, which is a command-line program with no library API.

## Compiling

Add `dist/zlib/zlib.c` to your program and `dist/zlib` to the include path. Programs use `#include <zlib.h>` as usual.

```
cl /Idist/zlib program.c dist/zlib/zlib.c
cc -Idist/zlib program.c dist/zlib/zlib.c -o program
```

## Defines

Set these with `-DNAME` (`/DNAME` for `cl`) when compiling `zlib.c`. Those marked "both" change the API or data structures, so also set them when compiling every file of your program that includes `zlib.h`.

### Reducing what is included

| Define | Effect | Set for |
| --- | --- | --- |
| `Z_SOLO` | Only the core `deflate`/`inflate`, without the C library. Removes the `gz*` functions, `compress` and `uncompress`. You must provide `zalloc` and `zfree`. | both |
| `NO_GZCOMPRESS` | The `gz*` functions can't write, so a program using only them for reading doesn't link `deflate`. | `zlib.c` |
| `NO_GZIP` | `deflate` can't write and `inflate` can't read the gzip format. | `zlib.c` |

### Speed and memory

| Define | Effect | Set for |
| --- | --- | --- |
| `FASTEST` | `deflate` only has the fastest algorithm. All levels compress like level 1. | `zlib.c` |
| `MAX_WBITS=n` | Largest window, 8 to 15, default 15. Memory use of `deflate`/`inflate` is proportional to the window. | both |
| `MAX_MEM_LEVEL=n` | Largest `memLevel`, 1 to 9, default 9. | both |
| `LIT_MEM` | `deflate` is 1% to 2% faster and uses more memory. | `zlib.c` |
| `BUILDFIXED` | Builds the fixed `inflate` tables at run time, for smaller code. | `zlib.c` |
| `DYNAMIC_CRC_TABLE` | Builds the CRC tables at run time, for smaller code. | `zlib.c` |

### Compatibility

| Define | Effect | Set for |
| --- | --- | --- |
| `Z_PREFIX` | Prefixes all public names with `z_`, to avoid clashes with another copy of zlib in the program. | both |
| `ZLIB_CONST` | Input pointers in the API, such as `next_in`, become `const`. | both |
| `_FILE_OFFSET_BITS=64` | Makes `z_off_t` 64 bits on 32-bit POSIX systems. | both |
| `ZLIB_WINAPI` | With `WIN32` defined, public functions use the `WINAPI` calling convention. | both |

### Inflate behavior

| Define | Effect | Set for |
| --- | --- | --- |
| `INFLATE_STRICT` | Rejects distances larger than the window size in the data's header. | `zlib.c` |
| `PKZIP_BUG_WORKAROUND` | Accepts some invalid data written by old PKZIP versions. | `zlib.c` |
| `INFLATE_ALLOW_INVALID_DISTANCE_TOOFAR_ARRR` | Accepts invalid distances, for recovering data. Don't use it with untrusted input. | `zlib.c` |

### Debugging

| Define | Effect | Set for |
| --- | --- | --- |
| `ZLIB_DEBUG` | Enables internal assertions and trace output. | `zlib.c` |
