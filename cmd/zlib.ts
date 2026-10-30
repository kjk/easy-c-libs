// Creates the zlib amalgamation in dist/zlib and tests it.
// Run from anywhere: bun cmd/zlib.ts

import { amalgamate, buildAndRunTest, latestTag, syncRepo, updateVersions } from "./lib.ts";

const LIB = "zlib";
const URL = "https://github.com/madler/zlib";
const OUTPUT = "zlib.c";

const { tag, version } = latestTag(URL, /^v(\d+(?:\.\d+)*)$/);
const commit = syncRepo(LIB, URL, tag);

amalgamate({
  lib: LIB,
  url: URL,
  ref: tag,
  refKind: "tag",
  commit,
  version,
  srcDir: ".",
  cFiles: [
    "adler32.c",
    "compress.c",
    "crc32.c",
    "deflate.c",
    "gzclose.c",
    "gzlib.c",
    "gzread.c",
    "gzwrite.c",
    "infback.c",
    "inffast.c",
    "inflate.c",
    "inftrees.c",
    "trees.c",
    "uncompr.c",
    "zutil.c",
  ],
  output: OUTPUT,
  publicHeaders: ["zlib.h", "zconf.h"],
  licenseFile: "LICENSE",
  // Must be defined before the first system header, as gzguts.h is not first.
  defines: `#ifndef _LARGEFILE64_SOURCE
#define _LARGEFILE64_SOURCE 1
#endif
#ifdef _WIN32
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef _CRT_NONSTDC_NO_DEPRECATE
#define _CRT_NONSTDC_NO_DEPRECATE
#endif
#endif
#if defined(DYNAMIC_CRC_TABLE) || defined(BUILDFIXED)
#define Z_ONCE
#endif
`,
  // Its tables are inside a function, in both inflate.c and infback.c.
  inlineHeaders: ["inffixed.h"],
  staticKeywords: ["local"],
  transformSource: (name, text) => {
    if (name === "compress.c" || name === "uncompr.c") return `#ifndef Z_SOLO\n${text}\n#endif\n`;
    if (!/^gz\w+\.[ch]$/.test(name)) return text;
    // These files have macros that clash with deflate.h and inflate.h.
    return `#ifndef Z_SOLO\n${text.replace(/\b(GZIP|LOOK|COPY)\b/g, "GZ_$1")}\n#endif\n`;
  },
  // Does what ./configure does to zconf.h. Doing it with a define on the
  // compiler command line would make programs that omit it see other types.
  transformHeader: (name, text) => {
    if (name !== "zconf.h") return text;
    return text
      .replace("#if HAVE_UNISTD_H-0", "#if HAVE_UNISTD_H-0 || !defined(_WIN32)")
      .replace("#if HAVE_STDARG_H-0", "#if 1");
  },
});

updateVersions(LIB, URL, tag, version, commit);
buildAndRunTest(LIB, OUTPUT);
