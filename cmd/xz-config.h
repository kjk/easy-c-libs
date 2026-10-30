/*
 * Replaces the config.h that xz's configure step generates. It is inlined into
 * dist/xz/lzma.c. Settings can be changed with defines on the compiler command
 * line, see docs/xz.md.
 */
#ifndef XZ_CONFIG_H_INCLUDED
#define XZ_CONFIG_H_INCLUDED

#define PACKAGE_NAME "XZ Utils"
#define PACKAGE_BUGREPORT "xz@tukaani.org"
#define PACKAGE_URL "https://tukaani.org/xz/"

#define HAVE_STDBOOL_H 1
#define HAVE__BOOL 1
#define HAVE_STDINT_H 1
#define HAVE_INTTYPES_H 1

#ifndef ASSUME_RAM
#define ASSUME_RAM 128
#endif

/* Like upstream's release builds. Must come before assert.h is included. */
#if !defined(XZ_DEBUG) && !defined(NDEBUG)
#define NDEBUG 1
#endif

/* Names of functions that come from outside of liblzma. */
#define TUKLIB_SYMBOL_PREFIX lzma_

#define HAVE_CHECK_CRC32 1
#define HAVE_CHECK_CRC64 1
#define HAVE_CHECK_SHA256 1

#define HAVE_MF_HC3 1
#define HAVE_MF_HC4 1
#define HAVE_MF_BT2 1
#define HAVE_MF_BT3 1
#define HAVE_MF_BT4 1

#define HAVE_ENCODERS 1
#define HAVE_ENCODER_LZMA1 1
#define HAVE_ENCODER_LZMA2 1
#define HAVE_ENCODER_X86 1
#define HAVE_ENCODER_POWERPC 1
#define HAVE_ENCODER_IA64 1
#define HAVE_ENCODER_ARM 1
#define HAVE_ENCODER_ARMTHUMB 1
#define HAVE_ENCODER_ARM64 1
#define HAVE_ENCODER_SPARC 1
#define HAVE_ENCODER_RISCV 1
#define HAVE_ENCODER_DELTA 1

#define HAVE_DECODERS 1
#define HAVE_DECODER_LZMA1 1
#define HAVE_DECODER_LZMA2 1
#define HAVE_DECODER_X86 1
#define HAVE_DECODER_POWERPC 1
#define HAVE_DECODER_IA64 1
#define HAVE_DECODER_ARM 1
#define HAVE_DECODER_ARMTHUMB 1
#define HAVE_DECODER_ARM64 1
#define HAVE_DECODER_SPARC 1
#define HAVE_DECODER_RISCV 1
#define HAVE_DECODER_DELTA 1

#define HAVE_LZIP_DECODER 1
#define HAVE_MICROLZMA 1

#if defined(_WIN64) || defined(__LP64__)
#define SIZEOF_SIZE_T 8
#elif defined(_WIN32) || defined(__ILP32__) || defined(__i386__) || defined(__arm__)
#define SIZEOF_SIZE_T 4
#else
#define SIZEOF_SIZE_T __SIZEOF_SIZE_T__
#endif

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define WORDS_BIGENDIAN 1
#endif

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86) || defined(__aarch64__) || defined(_M_ARM64)
#define TUKLIB_FAST_UNALIGNED_ACCESS 1
#endif

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
#define HAVE_IMMINTRIN_H 1
#define HAVE__MM_MOVEMASK_EPI8 1
#if defined(__x86_64__) || defined(_M_X64)
#define HAVE_USABLE_CLMUL 1
#endif
#endif

#if defined(__GNUC__) || defined(__clang__)
#define HAVE___BUILTIN_BSWAPXX 1
#define HAVE___BUILTIN_ASSUME_ALIGNED 1
#define HAVE_FUNC_ATTRIBUTE_CONSTRUCTOR 1
#if defined(__x86_64__) || defined(__i386__)
#define HAVE_CPUID_H 1
#endif
#endif

#if defined(_WIN32) && !defined(__CYGWIN__)

#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef XZ_NO_THREADS
#define MYTHREAD_VISTA 1
#endif

#else /* POSIX */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE 1
#endif
#define HAVE_SYS_PARAM_H 1
#define HAVE_CLOCK_GETTIME 1
#define HAVE_CLOCK_MONOTONIC 1
#ifndef XZ_NO_THREADS
#define MYTHREAD_POSIX 1
#endif

#if defined(__APPLE__)
#define TUKLIB_PHYSMEM_SYSCTL 1
#define TUKLIB_CPUCORES_SYSCTL 1
#else
#define TUKLIB_PHYSMEM_SYSCONF 1
#define TUKLIB_CPUCORES_SYSCONF 1
#define HAVE_PTHREAD_CONDATTR_SETCLOCK 1
#endif

#if defined(__linux__)
#define HAVE_BYTESWAP_H 1
#define TUKLIB_CPUCORES_SCHED_GETAFFINITY 1
#undef TUKLIB_CPUCORES_SYSCONF
#endif

#endif /* POSIX */

#endif /* XZ_CONFIG_H_INCLUDED */
