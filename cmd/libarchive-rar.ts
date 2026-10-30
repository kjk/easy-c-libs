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
`;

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
