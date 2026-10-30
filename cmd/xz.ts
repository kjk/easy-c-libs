// Creates the xz (liblzma) amalgamation in dist/xz and tests it.
// Run from anywhere: bun cmd/xz.ts

import { copyFileSync, mkdirSync, readdirSync } from "node:fs";
import { join } from "node:path";
import { ROOT, amalgamate, buildAndRunTest, latestTag, readSource, syncRepo, updateVersions } from "./lib.ts";

const LIB = "xz";
const URL = "https://github.com/tukaani-project/xz";
const OUTPUT = "lzma.c";

const SOURCE_DIRS = ["check", "common", "delta", "lz", "lzma", "rangecoder", "simple"];

// Upstream test files. xz verifies each file's integrity check when decoding.
const FIXTURES = [
  "good-1-lzma2-1.xz",
  "good-1-check-crc32.xz",
  "good-1-check-sha256.xz",
  "good-1-arm64-lzma2-1.xz",
  "good-1-delta-lzma2.tiff.xz",
  "good-unknown_size-with_eopm.lzma",
];

const { tag, version } = latestTag(URL, /^v(\d+(?:\.\d+)*)$/);
const commit = syncRepo(LIB, URL, tag);
const repo = join(ROOT, ".work", LIB);
const liblzma = join(repo, "src", "liblzma");

const cFiles = SOURCE_DIRS.flatMap((dir) =>
  readdirSync(join(liblzma, dir))
    .filter((f) => f.endsWith(".c") && !/(_small|_tablegen|_consts_gen)\.c$/.test(f))
    .sort()
    .map((f) => `liblzma/${dir}/${f}`),
);
cFiles.push("common/tuklib_physmem.c", "common/tuklib_cpucores.c");

// The subheaders of lzma.h can't be included on their own, so programs don't
// see them and they can be part of lzma.h.
function singleHeader(text: string): string {
  const api = join(liblzma, "api");
  const merged = text.replace(/^#include "(lzma\/[^"]+)"$/gm, (_, name) => readSource(join(api, name)));
  // Without LZMA_API_STATIC the Windows declarations assume a DLL.
  return `#ifndef LZMA_API_STATIC\n#define LZMA_API_STATIC\n#endif\n${merged}`;
}

amalgamate({
  lib: LIB,
  url: URL,
  ref: tag,
  refKind: "tag",
  commit,
  version,
  srcDir: "src",
  includeDirs: [
    "src/liblzma/api",
    ...SOURCE_DIRS.map((dir) => `src/liblzma/${dir}`),
    "src/common",
  ],
  cFiles,
  output: OUTPUT,
  publicHeaders: ["lzma.h"],
  licenseFile: "COPYING.0BSD",
  defines: `#ifndef LZMA_API_STATIC
#define LZMA_API_STATIC
#endif
#define HAVE_CONFIG_H 1
`,
  // fastpos.h, lzma_decoder.h and lzma_encoder.h have code that is only there
  // if these came first.
  firstHeaders: ["sysdefs.h", "lzma_common.h", "lz_decoder.h", "lz_encoder.h"],
  // These are written for being included by each file on its own.
  inlineHeaders: ["crc_x86_clmul.h"],
  attributes: ["alignas", "lzma_attribute", "lzma_attr_\\w+", "tuklib_attr_\\w+"],
  transformSource: (name, text) => {
    const fixed = text.replace("#\tinclude <config.h>", '#include "config.h"');
    // Upstream leaves these files out of a build without threads.
    if (/(_mt\.c|outqueue\.[ch])$/.test(name)) return `#ifdef MYTHREAD_ENABLED\n${fixed}\n#endif\n`;
    // The encoder and decoder each have their own type with this name.
    return /decoder\.[ch]$/.test(name) ? fixed.replace(/\blzma_lz_options\b/g, "lzma_lz_decoder_options") : fixed;
  },
  transformHeader: (name, text) => (name === "lzma.h" ? singleHeader(text) : text),
});

const fixturesDir = join(ROOT, "tests", LIB, "fixtures");
mkdirSync(fixturesDir, { recursive: true });
for (const name of FIXTURES) {
  copyFileSync(join(repo, "tests", "files", name), join(fixturesDir, name));
}

updateVersions(LIB, URL, tag, version, commit);
buildAndRunTest(LIB, OUTPUT);
