// Creates the bzip2 amalgamation in dist/bzip2 and tests it.
// Run from anywhere: bun cmd/bzip2.ts

import { copyFileSync, mkdirSync } from "node:fs";
import { join } from "node:path";
import { ROOT, amalgamate, buildAndRunTest, latestTag, syncRepo, updateVersions } from "./lib.ts";

const LIB = "bzip2";
const URL = "https://sourceware.org/git/bzip2.git";
const OUTPUT = "bzip2.c";

// Sample files of the original repo: compressed data and what it decompresses to.
const FIXTURES = ["sample1.bz2", "sample1.ref"];

const { tag, version } = latestTag(URL, /^bzip2-(\d+(?:\.\d+)*)$/);
const commit = syncRepo(LIB, URL, tag);

amalgamate({
  lib: LIB,
  url: URL,
  ref: tag,
  refKind: "tag",
  commit,
  version,
  srcDir: ".",
  cFiles: ["blocksort.c", "huffman.c", "crctable.c", "randtable.c", "compress.c", "decompress.c", "bzlib.c"],
  output: OUTPUT,
  publicHeaders: ["bzlib.h"],
  licenseFile: "LICENSE",
  defines: `#ifdef _WIN32
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef _CRT_NONSTDC_NO_DEPRECATE
#define _CRT_NONSTDC_NO_DEPRECATE
#endif
#endif
`,
});

const fixturesDir = join(ROOT, "tests", LIB, "fixtures");
mkdirSync(fixturesDir, { recursive: true });
for (const name of FIXTURES) {
  copyFileSync(join(ROOT, ".work", LIB, name), join(fixturesDir, name));
}

updateVersions(LIB, URL, tag, version, commit);
buildAndRunTest(LIB, OUTPUT);
