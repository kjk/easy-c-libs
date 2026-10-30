# zlib-ng

Amalgamation of [zlib-ng](https://github.com/zlib-ng/zlib-ng), a faster replacement for zlib. The version is in `versions.txt`.

This is zlib-ng's zlib compatible API, not its native `zng_` API. It has the same functions and types as [zlib](zlib.md), including the gzip file functions, and `zlibVersion()` returns a zlib version with `.zlib-ng` added, like `1.3.1.zlib-ng`. Use it or `dist/zlib` in a program, not both: they define the same functions.

## Compiling

Add `dist/zlib-ng/zlib-ng.c` to your program and `dist/zlib-ng` to the include path. Programs use `#include <zlib.h>` as usual.

```
cl /Idist/zlib-ng program.c dist/zlib-ng/zlib-ng.c
cc -Idist/zlib-ng program.c dist/zlib-ng/zlib-ng.c -o program
```

No flags such as `-mavx2` are needed, and the program still runs on CPUs without those features. On x86 and x64, `zlib-ng.c` has SIMD code for SSE2 up to AVX-512, and picks what to use at run time based on the CPU.

To use it with libarchive-rar, see [its page](libarchive-rar.md).

## Defines

Set these with `-DNAME` (`/DNAME` for `cl`) when compiling `zlib-ng.c`. Those marked "both" change the API or data structures, so also set them when compiling every file of your program that includes `zlib.h`.

### CPU features

These are specific to this amalgamation. Use them if your compiler can't compile the code for a feature.

| Define | Effect | Set for |
| --- | --- | --- |
| `ZLIBNG_NO_AVX512` | No AVX-512 code. | `zlib-ng.c` |
| `ZLIBNG_NO_AVX2` | No AVX2 or AVX-512 code. | `zlib-ng.c` |
| `ZLIBNG_NO_SIMD` | Only generic C code, which is much slower. | `zlib-ng.c` |

### Speed and memory

| Define | Effect | Set for |
| --- | --- | --- |
| `HASH_SIZE=32768u GZBUFSIZE=8192 NO_LIT_MEM` | Upstream's reduced memory configuration, which lowers speed and compression. | `zlib-ng.c` |
| `NO_QUICK_STRATEGY` | Doesn't use the faster `deflate_quick` strategy for level 1. | `zlib-ng.c` |
| `NO_MEDIUM_STRATEGY` | Doesn't use the `deflate_medium` strategy for levels 3 to 6. | `zlib-ng.c` |
| `WITHOUT_CHORBA` | Doesn't use the Chorba CRC algorithm. | `zlib-ng.c` |
| `WITHOUT_CHORBA_SSE` | Doesn't use the SSE versions of the Chorba CRC algorithm. | `zlib-ng.c` |

### Reducing what is included

| Define | Effect | Set for |
| --- | --- | --- |
| `NO_GZCOMPRESS` | The `gz*` functions can't write. | `zlib-ng.c` |
| `NO_GZIP` | `deflate` can't write and `inflate` can't read the gzip format. | `zlib-ng.c` |

### Inflate behavior

| Define | Effect | Set for |
| --- | --- | --- |
| `INFLATE_STRICT` | Strict checking of distances. | `zlib-ng.c` |
| `INFLATE_ALLOW_INVALID_DISTANCE_TOOFAR_ARRR` | Accepts invalid distances, filling with zeros. For recovering data. Don't use it with untrusted input. | `zlib-ng.c` |

### Debugging

| Define | Effect | Set for |
| --- | --- | --- |
| `ZLIB_DEBUG` | Enables internal assertions and trace output. | `zlib-ng.c` |

## Not available here

- SIMD on ARM, Power, RISC-V, s390 and LoongArch. On those CPUs only the generic C code is used, which should work but wasn't tested, as there's no such system here. The speedups of zlib-ng are then much smaller.
- `DISABLE_RUNTIME_CPU_DETECTION`, which doesn't compile.
- `Z_SOLO` and `Z_PREFIX`, which zlib has. They haven't been tried here.
- The native `zng_` API.

## How well this was tested

The test checks CRC and Adler results against simple implementations in the test, at many lengths and offsets, all compression levels and strategies, repeating data for the copy code, and files written by other programs. It passes with `cl` and clang on Windows, and with gcc and clang on Linux, also with `-fsanitize=address,undefined`.

The machine used has AVX2 but no AVX-512, so the AVX-512 code is compiled but has never been run. If that matters, test on a machine that has it, or set `ZLIBNG_NO_AVX512`. The SSE and generic code was run by turning off the newer features with the defines above, with gcc and `cl`.
