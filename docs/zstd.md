# zstd

Amalgamation of [zstd](https://github.com/facebook/zstd). The version is in `versions.txt`.

## Compiling

Add `dist/zstd/zstd.c` to your program and `dist/zstd` to the include path. Programs include `<zstd.h>`, `<zstd_errors.h>` and `<zdict.h>` as usual.

```
cl /Idist/zstd program.c dist/zstd/zstd.c
cc -Idist/zstd program.c dist/zstd/zstd.c -o program
```

On Linux with glibc older than 2.34, add `-pthread`.

`zstd.c` is built the way upstream's single-file library is, and that fixes a few settings:

- Multithreading is on. Use `ZSTD_NO_MULTITHREAD` below to turn it off.
- Support for legacy formats, from before zstd 0.8, is off.
- The assembly version of the Huffman decoder isn't used, so decompression can be somewhat slower than a normal build on x64.
- Tracing is off.

## Defines

Set these with `-DNAME` (`/DNAME` for `cl`) when compiling `zstd.c`. None of them need to be set for your program.

### Threads

| Define | Effect |
| --- | --- |
| `ZSTD_NO_MULTITHREAD` | No threads, so there's no need for `-pthread`. Setting `ZSTD_c_nbWorkers` to more than 0 returns an error. This define is specific to this amalgamation. |

### Smaller code

The compression levels use different internal strategies. Excluding a strategy removes its code, and levels that use it fall back to another one, so they compress differently.

| Define | Effect |
| --- | --- |
| `HUF_FORCE_DECOMPRESS_X1` or `HUF_FORCE_DECOMPRESS_X2` | Only one of the two Huffman decoders. `X1` is smallest. |
| `ZSTD_FORCE_DECOMPRESS_SEQUENCES_SHORT` or `ZSTD_FORCE_DECOMPRESS_SEQUENCES_LONG` | Only one of the two sequence decoders. `SHORT` is smallest. |
| `ZSTD_EXCLUDE_DFAST_BLOCK_COMPRESSOR` | Excludes the `dfast` strategy. |
| `ZSTD_EXCLUDE_GREEDY_BLOCK_COMPRESSOR` | Excludes the `greedy` strategy. |
| `ZSTD_EXCLUDE_LAZY_BLOCK_COMPRESSOR` | Excludes the `lazy` strategy. |
| `ZSTD_EXCLUDE_LAZY2_BLOCK_COMPRESSOR` | Excludes the `lazy2` strategy. |
| `ZSTD_EXCLUDE_BTLAZY2_BLOCK_COMPRESSOR` | Excludes the `btlazy2` strategy. |
| `ZSTD_EXCLUDE_BTOPT_BLOCK_COMPRESSOR` | Excludes the `btopt` strategy. |
| `ZSTD_EXCLUDE_BTULTRA_BLOCK_COMPRESSOR` | Excludes the `btultra` and `btultra2` strategies. |
| `ZSTD_NO_INLINE` | Disables inlining. |
| `ZSTD_STRIP_ERROR_STRINGS` | Removes the messages returned by `ZSTD_getErrorName`. |
| `ZSTD_NO_UNUSED_FUNCTIONS` | Hides some functions zstd doesn't use, which also use a lot of stack space. |

For the smallest decompressor, combine `HUF_FORCE_DECOMPRESS_X1`, `ZSTD_FORCE_DECOMPRESS_SEQUENCES_SHORT`, `ZSTD_NO_INLINE` and `ZSTD_STRIP_ERROR_STRINGS`, and let the linker remove unused functions with `-ffunction-sections -Wl,--gc-sections` (`/Gy /OPT:REF` for `cl`).

### CPU features

| Define | Effect |
| --- | --- |
| `STATIC_BMI2=0` or `1` | Forces BMI2 instructions off or on. By default it follows the compilation target. |
| `DYNAMIC_BMI2=0` or `1` | Turns off or on the check at run time for BMI2 instructions. By default it's on for x64 with clang or gcc. |
| `ZSTD_NO_INTRINSICS` | Doesn't use explicit intrinsics. Compiler builtins are still used. |
| `HUF_DISABLE_FAST_DECODE` | Doesn't use the newer fast Huffman decoding loops, in case they are slower on your platform. |

### Memory

| Define | Effect |
| --- | --- |
| `ZSTD_DECODER_INTERNAL_BUFFER=n` | Extra memory in bytes that decompression uses to store literals, default 64 KB. Less memory can make decompression slightly slower. |

### Debugging

| Define | Effect |
| --- | --- |
| `DEBUGLEVEL=n` | At 1 or higher enables internal assertions, at 2 or higher trace output too. Default 0. |
