# lz4

Amalgamation of [lz4](https://github.com/lz4/lz4). The version is in `versions.txt`.

## Compiling

Add `dist/lz4/lz4.c` to your program and `dist/lz4` to the include path. Programs include `<lz4.h>`, `<lz4hc.h>`, `<lz4frame.h>` and `<lz4file.h>` as usual.

```
cl /Idist/lz4 program.c dist/lz4/lz4.c
cc -Idist/lz4 program.c dist/lz4/lz4.c -o program
```

Unlike a normal build, `lz4.c` contains all of lz4: the block format, the high compression mode, the frame format and the file API. Unused functions are removed by the linker if you compile with `-ffunction-sections -Wl,--gc-sections` (`/Gy /OPT:REF` for `cl`).

`lz4.c` has its own private copy of xxhash, renamed to start with `LZ4_XXH`, so it doesn't clash with another copy in your program.

## Defines

Set these with `-DNAME` (`/DNAME` for `cl`) when compiling `lz4.c`. Those marked "both" change the API or memory sizes that programs see, so also set them when compiling every file of your program that includes an lz4 header.

### Speed and memory

| Define | Effect | Set for |
| --- | --- | --- |
| `LZ4_MEMORY_USAGE=n` | Hash table size is 2^n bytes, n from 10 to 20, default 14. Larger usually compresses better and is slower. | both |
| `LZ4_HEAPMODE=1` | `LZ4_compress_default` and similar functions allocate their hash table on the heap instead of the stack. | `lz4.c` |
| `LZ4HC_HEAPMODE=0` | The high compression functions use the stack instead of the heap. The stack space needed is large. | `lz4.c` |
| `LZ4F_HEAPMODE=1` | `LZ4F_compressFrame` uses the heap instead of the stack. | `lz4.c` |
| `LZ4_FAST_DEC_LOOP=0` or `1` | Turns the faster decompression loop off or on. By default it's on for x86, x64 and aarch64. | `lz4.c` |
| `LZ4_FORCE_MEMORY_ACCESS=n` | Method for unaligned memory access. 0 is `memcpy`, safe and portable. 1 uses packed structs. 2 is direct access, which violates the C standard. | `lz4.c` |
| `LZ4_FORCE_SW_BITCOUNT` | Doesn't use bit count instructions, for CPUs without them. | `lz4.c` |

### Output

| Define | Effect | Set for |
| --- | --- | --- |
| `LZ4_DISTANCE_MAX=n` | Largest match distance, default and maximum 65535. Lower values compress worse, for decoders with limited memory. | both |
| `LZ4_STATIC_LINKING_ONLY_ENDIANNESS_INDEPENDENT_OUTPUT` | Experimental. Big-endian systems produce the same output as little-endian ones. | `lz4.c` |

### Environment

| Define | Effect | Set for |
| --- | --- | --- |
| `LZ4_USER_MEMORY_FUNCTIONS` | Uses your `LZ4_malloc`, `LZ4_calloc` and `LZ4_free` instead of the C library's. | `lz4.c` |
| `LZ4_FREESTANDING=1` | No C standard library. Also requires `LZ4_memcpy`, `LZ4_memmove` and `LZ4_memset` to be defined as macros. Only the block functions in `lz4.h` and `lz4hc.h` are meant for this. | both |
| `LZ4_ALIGN_TEST=0` | Doesn't check the alignment of memory given as a compression state. | `lz4.c` |

### Debugging

| Define | Effect | Set for |
| --- | --- | --- |
| `LZ4_DEBUG=n` | Enables internal assertions at 1 or higher, and trace output above that. | `lz4.c` |

### Not available here

`LZ4_STATIC_LINKING_ONLY_DISABLE_MEMORY_ALLOCATION` doesn't compile, because `lz4.c` also contains the frame format, which needs allocation.
