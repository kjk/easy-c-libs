# bzip2

Amalgamation of [bzip2](https://sourceware.org/git/bzip2.git). The version is in `versions.txt`.

## Compiling

Add `dist/bzip2/bzip2.c` to your program and `dist/bzip2` to the include path. Programs use `#include <bzlib.h>` as usual.

```
cl /Idist/bzip2 program.c dist/bzip2/bzip2.c
cc -Idist/bzip2 program.c dist/bzip2/bzip2.c -o program
```

On Windows `bzlib.h` includes `windows.h`.

## Defines

Set these with `-DNAME` (`/DNAME` for `cl`) when compiling `bzip2.c`. Those marked "both" change the API, so also set them when compiling every file of your program that includes `bzlib.h`.

| Define | Effect | Set for |
| --- | --- | --- |
| `BZ_NO_STDIO` | Removes everything that uses `stdio.h`: the file API (`BZ2_bzopen`, `BZ2_bzReadOpen` and others) and error messages. You must provide `void bz_internal_error(int errcode)`, which is called on an internal error and shouldn't return. | both |
| `BZ_STRICT_ANSI` | Doesn't use the non-ANSI `fdopen`, so `BZ2_bzdopen` always fails. | `bzip2.c` |
| `BZ_DEBUG=1` | Enables internal assertions. | `bzip2.c` |
