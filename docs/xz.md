# xz

Amalgamation of liblzma, the library of [xz](https://github.com/tukaani-project/xz). The version is in `versions.txt`.

## Compiling

Add `dist/xz/lzma.c` to your program and `dist/xz` to the include path. Programs use `#include <lzma.h>` as usual. The headers in the `lzma/` directory of a normal install are part of `lzma.h` here. Programs can't include those directly, so this doesn't affect them.

```
cl /Idist/xz program.c dist/xz/lzma.c
cc -Idist/xz program.c dist/xz/lzma.c -o program
```

On Linux with glibc older than 2.34, add `-pthread`.

All formats, filters, match finders and integrity checks are included. Let the linker remove what you don't use with `-ffunction-sections -Wl,--gc-sections` (`/Gy /OPT:REF` for `cl`).

## Defines

Set these with `-DNAME` (`/DNAME` for `cl`) when compiling `lzma.c`. None of them need to be set for your program.

| Define | Effect |
| --- | --- |
| `XZ_NO_THREADS` | No threads, so there's no need for `-pthread`. `lzma_stream_encoder_mt` and `lzma_stream_decoder_mt` don't exist, and using them is a link error. This define is specific to this amalgamation. |
| `ASSUME_RAM=n` | Memory in MiB that `lzma_physmem` assumes if it can't get the amount from the system, default 128. |
| `XZ_DEBUG` | Enables internal assertions. This define is specific to this amalgamation. |
| `TUKLIB_USE_UNSAFE_TYPE_PUNNING` | Unaligned memory access with casts instead of `memcpy`, for old compilers on which that is faster. It violates the C standard. |
| `TUKLIB_USE_UNSAFE_ALIGNED_READS` | Aligned reads with casts instead of `memcpy`, for the same reason. |

## Not available here

Upstream's build can leave out individual encoders, decoders, match finders and integrity checks, and has a small mode that uses less code. These work by choosing which files to compile, so they don't exist in a single file.

The CRC code uses CLMUL instructions on x64 if the CPU has them. The ARM64 and LoongArch CRC instructions aren't used, so on those CPUs CRCs are calculated with the slower generic code.
