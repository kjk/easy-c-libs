# libarchive-rar

Amalgamation of the `rar` branch of [kjk/libarchive](https://github.com/kjk/libarchive), a fork of libarchive with more complete RAR support. The version is in `versions.txt`.

## Compiling

Add `dist/libarchive-rar/libarchive.c` to your program and `dist/libarchive-rar` to the include path. Programs use `#include <archive.h>` and `#include <archive_entry.h>` as usual.

```
cl /Idist/libarchive-rar program.c dist/libarchive-rar/libarchive.c
cc -Idist/libarchive-rar program.c dist/libarchive-rar/libarchive.c -o program
```

This needs no other libraries, apart from `-lbcrypt` with MinGW. What works depends on what you enable below:

- Always: RAR, RAR5, tar, cpio, ar, ISO9660, LHA, mtree and WARC, and ZIP and 7z entries that are stored or use compression that needs no library. Also the uuencode, compress and RPM filters.
- Without a compression library, gzip, bzip2, xz, lzma, lz4 and zstd data can only be handled by running an external program of that name, if there is one.
- On Windows, ZIP encryption and the digests in mtree and others work out of the box, using the system's BCrypt.

## Defines

Set these with `-DNAME` (`/DNAME` for `cl`) when compiling `libarchive.c`. None of them need to be set for your program.

### Compression libraries

The amalgamations in `dist/` work for these, or you can link a library installed on your system. Add its directory to the include path and, for an amalgamation, its `.c` file to the build. They can be combined in any way.

| Library | Defines | Enables |
| --- | --- | --- |
| [zlib](zlib.md), `dist/zlib/zlib.c` | `HAVE_ZLIB_H=1 HAVE_LIBZ=1` | gzip filter. Deflate in ZIP, 7z and CAB. Compressed ISO9660. Faster CRC calculation. |
| [bzip2](bzip2.md), `dist/bzip2/bzip2.c` | `HAVE_BZLIB_H=1 HAVE_LIBBZ2=1` | bzip2 filter. bzip2 in ZIP and 7z. |
| [xz](xz.md), `dist/xz/lzma.c` | `HAVE_LZMA_H=1 HAVE_LIBLZMA=1 HAVE_LZMA_STREAM_ENCODER_MT=1` | xz and lzma filters, the first with threads. LZMA in ZIP and 7z. |
| [lz4](lz4.md), `dist/lz4/lz4.c` | `HAVE_LZ4_H=1 HAVE_LZ4HC_H=1 HAVE_LIBLZ4=1` | lz4 filter. |
| [zstd](zstd.md), `dist/zstd/zstd.c` | `HAVE_ZSTD_H=1 HAVE_LIBZSTD=1 HAVE_ZSTD_compressStream=1 HAVE_ZSTD_minCLevel=1` | zstd filter. zstd in ZIP and 7z. |

With all of them, on Linux or macOS:

```
cc -Idist/libarchive-rar -Idist/zlib -Idist/bzip2 -Idist/xz -Idist/lz4 -Idist/zstd \
  -DHAVE_ZLIB_H=1 -DHAVE_LIBZ=1 \
  -DHAVE_BZLIB_H=1 -DHAVE_LIBBZ2=1 \
  -DHAVE_LZMA_H=1 -DHAVE_LIBLZMA=1 -DHAVE_LZMA_STREAM_ENCODER_MT=1 \
  -DHAVE_LZ4_H=1 -DHAVE_LZ4HC_H=1 -DHAVE_LIBLZ4=1 \
  -DHAVE_ZSTD_H=1 -DHAVE_LIBZSTD=1 -DHAVE_ZSTD_compressStream=1 -DHAVE_ZSTD_minCLevel=1 \
  program.c dist/libarchive-rar/libarchive.c dist/zlib/zlib.c dist/bzip2/bzip2.c \
  dist/xz/lzma.c dist/lz4/lz4.c dist/zstd/zstd.c -o program
```

With `cl`, use `/I` and `/D` instead of `-I` and `-D`. With glibc older than 2.34, add `-pthread`.

To set the defines of those libraries, see their pages.

[zlib-ng](zlib-ng.md) is a faster replacement for zlib. To use it, use the same defines as zlib, with `-Idist/zlib-ng` and `dist/zlib-ng/zlib-ng.c` instead of the zlib ones. Don't use both.

### Encryption and digests on Linux

These are needed for encrypted ZIP files, and for the digests in mtree and XAR. On Windows they are on by default. On macOS libarchive uses the system's CommonCrypto for encryption, though that hasn't been tested.

Install OpenSSL, link with `-lcrypto`, and set:

```
-DHAVE_LIBCRYPTO=1 -DHAVE_OPENSSL_EVP_H=1 -DHAVE_PKCS5_PBKDF2_HMAC_SHA1=1
-DARCHIVE_CRYPTO_MD5_OPENSSL=1 -DARCHIVE_CRYPTO_SHA1_OPENSSL=1 -DARCHIVE_CRYPTO_SHA256_OPENSSL=1
-DARCHIVE_CRYPTO_SHA384_OPENSSL=1 -DARCHIVE_CRYPTO_SHA512_OPENSSL=1
```

### XAR format

Reading XAR needs an XML parser, zlib and the MD5 and SHA1 digests from above. Writing it needs libxml2.

| Platform | Defines | Link with |
| --- | --- | --- |
| Windows | `HAVE_XMLLITE_H=1 HAVE_LIBXMLLITE=1` | `xmllite.lib ole32.lib` |
| Linux, macOS | `HAVE_EXPAT_H=1 HAVE_LIBEXPAT=1` | `-lexpat` |

### Other

| Define | Effect |
| --- | --- |
| `HAVE_ICONV=1 HAVE_ICONV_H=1 ICONV_CONST=` | Converts between more character sets with iconv, which is part of glibc. Elsewhere link with `-liconv`. |
| `ARCHIVE_XATTR_LINUX=1 HAVE_SYS_XATTR_H=1 HAVE_LISTXATTR=1 HAVE_LLISTXATTR=1 HAVE_FLISTXATTR=1 HAVE_GETXATTR=1 HAVE_LGETXATTR=1 HAVE_FGETXATTR=1 HAVE_SETXATTR=1 HAVE_LSETXATTR=1 HAVE_FSETXATTR=1` | Reads and restores extended attributes of files on Linux. |
| `DONT_FAIL_ON_CRC_ERROR=1` | Doesn't treat a wrong checksum as an error, in the formats and filters that check it. For recovering data and for fuzzing. |
| `_WIN32_WINNT=n` | Oldest Windows version to support, default `0x0A00` for Windows 10. |

## How well these were tested

- `tests/libarchive-rar/test_compression.c` writes and reads back each filter and each ZIP or 7z compression method it lists, with `cl` and clang on Windows, and gcc and clang on Linux. Each compression library was also built on its own with gcc.
- Encrypted ZIP and mtree digests were checked on Windows by default, and on Linux with OpenSSL, by writing and reading back.
- For XAR, it was only checked that libarchive reports having support. No XAR file was read.
- The iconv and extended attribute defines were only checked to compile and to pass the other tests.
- macOS hasn't been tested at all.

## Not configured here

Upstream can also use ACL libraries, libxml2, Nettle, mbedTLS, LZO and libb2. These haven't been tried with this amalgamation. Upstream's `build/cmake/config.h.in` lists the defines.
