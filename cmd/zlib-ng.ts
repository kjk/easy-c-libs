// Creates the zlib-ng amalgamation in dist/zlib-ng and tests it.
// Run from anywhere: bun cmd/zlib-ng.ts
//
// This is zlib-ng's zlib compatible API, so programs use it like zlib.

import { copyFileSync, mkdirSync, rmSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { ROOT, amalgamate, buildAndRunTest, latestTag, readSource, syncRepo, updateVersions } from "./lib.ts";

const LIB = "zlib-ng";
const URL = "https://github.com/zlib-ng/zlib-ng";
const OUTPUT = "zlib-ng.c";

// Upstream test files. The .gz was written by another program.
const FIXTURES = ["test/data/lcet10.txt", "test/data/paper-100k.pdf", "test/GH-979/pigz-2.6.tar.gz"];

const X86 = "defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)";

// A normal build compiles these with their own compiler flags, and picks one at
// run time based on the CPU. Pragmas do the same in a single file. cl needs neither.
// Files that call functions of an older CPU feature must come after them, as
// clang doesn't allow giving a function a target after its first call.
const AVX2 = "avx2,bmi2";
const AVX512 = "avx512f,avx512dq,avx512bw,avx512vl,bmi2";
const X86_FILES: Record<string, string> = {
  "arch/x86/x86_features.c": "xsave",
  "arch/x86/chorba_sse2.c": "sse2",
  "arch/x86/chunkset_sse2.c": "sse2",
  "arch/x86/compare256_sse2.c": "sse2",
  "arch/x86/slide_hash_sse2.c": "sse2",
  "arch/x86/adler32_ssse3.c": "ssse3",
  "arch/x86/chunkset_ssse3.c": "ssse3",
  "arch/x86/chorba_sse41.c": "sse4.1",
  "arch/x86/adler32_sse42.c": "sse4.2",
  "arch/x86/crc32_pclmulqdq.c": "ssse3,sse4.2,pclmul",
  "arch/x86/adler32_avx2.c": AVX2,
  "arch/x86/chunkset_avx2.c": AVX2,
  "arch/x86/compare256_avx2.c": AVX2,
  "arch/x86/slide_hash_avx2.c": AVX2,
  "arch/x86/adler32_avx512.c": AVX512,
  "arch/x86/chunkset_avx512.c": AVX512,
  "arch/x86/compare256_avx512.c": AVX512,
  "arch/x86/adler32_avx512_vnni.c": `${AVX512},avx512vnni`,
  "arch/x86/crc32_vpclmulqdq.c": "ssse3,sse4.2,pclmul,vpclmulqdq,avx512f",
};

function withTarget(text: string, target: string): string {
  return `#if defined(__clang__)
#pragma clang attribute push(__attribute__((target("${target}"))), apply_to=function)
#elif defined(__GNUC__)
#pragma GCC push_options
#pragma GCC target("${target}")
#endif
${text}
#if defined(__clang__)
#pragma clang attribute pop
#elif defined(__GNUC__)
#pragma GCC pop_options
#endif
`;
}

const DEFINES = `#define ZLIB_COMPAT 1
#define WITH_GZFILEOP 1
#define WITH_ALL_FALLBACKS 1
#ifndef _WIN32
#ifndef _LARGEFILE64_SOURCE
#define _LARGEFILE64_SOURCE 1
#endif
#ifndef __USE_LARGEFILE64
#define __USE_LARGEFILE64 1
#endif
#else
#ifndef _CRT_SECURE_NO_DEPRECATE
#define _CRT_SECURE_NO_DEPRECATE
#endif
#ifndef _CRT_NONSTDC_NO_DEPRECATE
#define _CRT_NONSTDC_NO_DEPRECATE
#endif
#endif
#if defined(__GNUC__) || defined(__clang__)
#define HAVE_ATTRIBUTE_ALIGNED 1
#define HAVE_BUILTIN_ASSUME_ALIGNED 1
#define HAVE_BUILTIN_CTZ 1
#define HAVE_BUILTIN_CTZLL 1
#endif
#if (${X86}) && !defined(ZLIBNG_NO_SIMD)
#define WITH_OPTIM 1
#define X86_FEATURES 1
#define X86_HAVE_XSAVE_INTRIN 1
#if defined(_MSC_VER)
#define HAVE_CPUID_MS 1
#else
#define HAVE_CPUID_GNU 1
#endif
#define X86_SSE2 1
#define X86_SSSE3 1
#define X86_SSE41 1
#define X86_SSE42 1
#define X86_PCLMULQDQ_CRC 1
#ifndef ZLIBNG_NO_AVX2
#define X86_AVX2 1
#endif
#if !defined(ZLIBNG_NO_AVX2) && !defined(ZLIBNG_NO_AVX512)
#define X86_AVX512 1
#define X86_AVX512VNNI 1
#define X86_VPCLMULQDQ_CRC 1
#endif
#endif
`;

// Also so that target pragmas don't apply to the declarations in these.
const SYSTEM_INCLUDES = `#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if (${X86}) && !defined(ZLIBNG_NO_SIMD)
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#else
#include <immintrin.h>
#endif
#endif
`;

const { tag, version } = latestTag(URL, /^(\d+(?:\.\d+)*)$/);
const commit = syncRepo(LIB, URL, tag);
const repo = join(ROOT, ".work", LIB);

// What upstream's build generates from its .in files, with an empty symbol prefix.
const generated = join(ROOT, ".work", `${LIB}-generated`);
rmSync(generated, { recursive: true, force: true });
mkdirSync(generated, { recursive: true });
const fromTemplate = (name: string) => readSource(join(repo, name)).replaceAll("@ZLIB_SYMBOL_PREFIX@", "");
writeFileSync(join(generated, "zlib.h"), fromTemplate("zlib.h.in"));
writeFileSync(join(generated, "gzread_mangle.h"), fromTemplate("gzread_mangle.h.in"));
writeFileSync(
  join(generated, "zconf.h"),
  fromTemplate("zconf.h.in")
    .replace('#include "zlib_name_mangling.h"\n', "")
    .replace("#ifdef HAVE_UNISTD_H ", "#if defined(HAVE_UNISTD_H) || !defined(_WIN32) "),
);

amalgamate({
  lib: LIB,
  url: URL,
  ref: tag,
  refKind: "tag",
  commit,
  version,
  srcDir: ".",
  includeDirs: [`../${LIB}-generated`, ".", "arch/generic", "arch/x86"],
  cFiles: [
    "adler32.c",
    "compress.c",
    "cpu_features.c",
    "crc32.c",
    "crc32_braid_comb.c",
    "deflate.c",
    "deflate_fast.c",
    "deflate_huff.c",
    "deflate_medium.c",
    "deflate_quick.c",
    "deflate_rle.c",
    "deflate_slow.c",
    "deflate_stored.c",
    "functable.c",
    "gzlib.c",
    "gzread.c",
    "gzwrite.c",
    "infback.c",
    "inflate.c",
    "inftrees.c",
    "insert_string.c",
    "insert_string_roll.c",
    "trees.c",
    "uncompr.c",
    "zutil.c",
    "arch/generic/adler32_c.c",
    "arch/generic/adler32_fold_c.c",
    "arch/generic/chunkset_c.c",
    "arch/generic/compare256_c.c",
    "arch/generic/crc32_braid_c.c",
    "arch/generic/crc32_chorba_c.c",
    "arch/generic/crc32_fold_c.c",
    "arch/generic/slide_hash_c.c",
    ...Object.keys(X86_FILES),
  ],
  output: OUTPUT,
  publicHeaders: ["zlib.h", "zconf.h"],
  licenseFile: "LICENSE.md",
  defines: DEFINES,
  // crc32_braid_tbl.h depends on macros from crc32_braid_p.h.
  firstHeaders: ["zbuild.h", "crc32_braid_p.h"],
  systemIncludes: SYSTEM_INCLUDES,
  attributes: ["ALIGNED_"],
  // Templates, included with different macros set, some twice by the same file.
  // The rest have code for specific CPU features, or tables with the same names.
  inlineHeaders: [
    "chunkset_tpl.h",
    "inffast_tpl.h",
    "match_tpl.h",
    "insert_string_tpl.h",
    "crc32_pclmulqdq_tpl.h",
    "crc32_fold_pclmulqdq_tpl.h",
    "crc32_fold_vpclmulqdq_tpl.h",
    "adler32_avx2_p.h",
    "adler32_avx512_p.h",
    "adler32_ssse3_p.h",
    "chunk_128bit_perm_idx_lut.h",
    "chunk_256bit_perm_idx_lut.h",
    "chunk_permute_table.h",
  ],
  transformSource: (name, source) => {
    // Shared headers go to the top without the #if around their #include, and
    // those of other CPUs have macros that change what the other files do.
    // assert.h has no include guard, and is in SYSTEM_INCLUDES.
    const text = source
      .replace(/^\s*#\s*include "arch\/(arm|loongarch|power|riscv|s390)\/.*$/gm, "")
      .replace(/^#\s*include <assert\.h>$/gm, "");
    const target = X86_FILES[name];
    // Declaring an existing function again under a target would change its target.
    if (target) return withTarget(text.replace(/^extern .*;$/gm, ""), target);
    // These files have macros that clash with deflate.h and inflate.h.
    return /^gz\w+\.[ch]$/.test(name) ? text.replace(/\b(GZIP|LOOK|COPY)\b/g, "GZ_$1") : text;
  },
});

const fixturesDir = join(ROOT, "tests", LIB, "fixtures");
mkdirSync(fixturesDir, { recursive: true });
for (const path of FIXTURES) {
  copyFileSync(join(repo, path), join(fixturesDir, path.split("/").pop()!));
}

updateVersions(LIB, URL, tag, version, commit);
buildAndRunTest(LIB, OUTPUT);
