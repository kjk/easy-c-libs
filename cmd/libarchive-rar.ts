// Creates the libarchive-rar amalgamation in dist/libarchive-rar and tests it.
// Run from anywhere: bun cmd/libarchive-rar.ts
// Set CC to choose a compiler (default: cl or clang on Windows, cc elsewhere).

import { readdirSync, mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { ROOT, amalgamate, buildAndRunTest, readSource, syncRepo, updateVersions } from "./lib.ts";

const LIB = "libarchive-rar";
const URL = "https://github.com/kjk/libarchive";
const BRANCH = "rar";

const SRC = join(ROOT, ".work", LIB, "libarchive");
const OUTPUT = "libarchive.c";

// Upstream test archives. The reader undoes the uuencoding via its uu filter.
const FIXTURES = [
  "test_read_format_rar.rar.uu",
  "test_read_format_rar_compress_normal.rar.uu",
  "test_read_format_rar5_stored.rar.uu",
  "test_read_format_rar5_multiple_files_solid.rar.uu",
];

const SYSTEM_INCLUDES = `#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>
#include <sys/types.h>
#include <sys/stat.h>
#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif
#ifdef MAJOR_IN_SYSMACROS
#include <sys/sysmacros.h>
#endif
#ifdef HAVE_LINUX_MAGIC_H
#include <linux/magic.h>
#endif
#ifdef HAVE_BCRYPT_H
#include <bcrypt.h>
#endif
#ifdef HAVE_WINIOCTL_H
#include <winioctl.h>
#endif
#ifdef HAVE_ZLIB_H
#include <zlib.h>
#endif
#ifdef HAVE_BZLIB_H
#include <bzlib.h>
#endif
#ifdef HAVE_LZMA_H
#include <lzma.h>
#endif
#ifdef HAVE_LZ4_H
#include <lz4.h>
#include <lz4frame.h>
#endif
#ifdef HAVE_LZ4HC_H
#include <lz4hc.h>
#endif
#ifdef HAVE_ZSTD_H
#include <zstd.h>
#endif
`;

// The other amalgamations libarchive can use, and the defines that enable them.
// Create those first, with their own scripts.
const DEPS: [string, string][] = [
  ["zlib", "zlib.c"],
  ["bzip2", "bzip2.c"],
  ["xz", "lzma.c"],
  ["lz4", "lz4.c"],
  ["zstd", "zstd.c"],
];
const DEP_DEFINES = [
  "HAVE_ZLIB_H=1",
  "HAVE_LIBZ=1",
  "HAVE_BZLIB_H=1",
  "HAVE_LIBBZ2=1",
  "HAVE_LZMA_H=1",
  "HAVE_LIBLZMA=1",
  "HAVE_LZMA_STREAM_ENCODER_MT=1",
  "HAVE_LZ4_H=1",
  "HAVE_LZ4HC_H=1",
  "HAVE_LIBLZ4=1",
  "HAVE_ZSTD_H=1",
  "HAVE_LIBZSTD=1",
  "HAVE_ZSTD_compressStream=1",
  "HAVE_ZSTD_minCLevel=1",
];

const commit = syncRepo(LIB, URL, BRANCH);
const version = readSource(join(SRC, "archive.h")).match(/ARCHIVE_VERSION_ONLY_STRING "([^"]+)"/)![1];

amalgamate({
  lib: LIB,
  url: URL,
  ref: BRANCH,
  refKind: "branch",
  commit,
  version,
  srcDir: "libarchive",
  cFiles: readdirSync(SRC)
    .filter((f) => f.endsWith(".c"))
    .sort(),
  output: OUTPUT,
  publicHeaders: ["archive.h", "archive_entry.h"],
  licenseFile: "COPYING",
  defines: `#ifndef LIBARCHIVE_STATIC
#define LIBARCHIVE_STATIC
#endif
#define HAVE_CONFIG_H 1
`,
  firstHeaders: ["archive_platform.h"],
  systemIncludes: SYSTEM_INCLUDES,
  undefBeforeFile: { "archive_write_set_format_7zip.c": ["CTIME"] },
  // Already in SYSTEM_INCLUDES. Including it again after the initguid.h of
  // archive_read_support_format_xar.c would redefine its GUIDs.
  transformSource: (_, text) => text.replace(/^#include <winioctl\.h>$/m, ""),
  // Without LIBARCHIVE_STATIC the Windows declarations assume a DLL.
  transformHeader: (_, text) => `#ifndef LIBARCHIVE_STATIC\n#define LIBARCHIVE_STATIC\n#endif\n${text}`,
});

const fixturesDir = join(ROOT, "tests", LIB, "fixtures");
mkdirSync(fixturesDir, { recursive: true });
for (const name of FIXTURES) {
  writeFileSync(join(fixturesDir, name), readSource(join(SRC, "test", name)));
}

updateVersions(LIB, URL, BRANCH, version, commit);
buildAndRunTest(LIB, OUTPUT);
buildAndRunTest(LIB, OUTPUT, { deps: DEPS, defines: DEP_DEFINES });
buildAndRunTest(LIB, OUTPUT, { name: "test_compression", deps: DEPS, defines: DEP_DEFINES });
// zlib-ng can replace zlib.
buildAndRunTest(LIB, OUTPUT, {
  name: "test_compression",
  deps: [["zlib-ng", "zlib-ng.c"]],
  defines: ["HAVE_ZLIB_H=1", "HAVE_LIBZ=1"],
});
