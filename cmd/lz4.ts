// Creates the lz4 amalgamation in dist/lz4 and tests it.
// Run from anywhere: bun cmd/lz4.ts

import { amalgamate, buildAndRunTest, latestTag, syncRepo, updateVersions } from "./lib.ts";

const LIB = "lz4";
const URL = "https://github.com/lz4/lz4";
const OUTPUT = "lz4.c";

const { tag, version } = latestTag(URL, /^v(\d+(?:\.\d+)*)$/);
const commit = syncRepo(LIB, URL, tag);

amalgamate({
  lib: LIB,
  url: URL,
  ref: tag,
  refKind: "tag",
  commit,
  version,
  srcDir: "lib",
  cFiles: ["lz4.c", "lz4hc.c", "lz4frame.c", "lz4file.c", "xxhash.c"],
  output: OUTPUT,
  publicHeaders: ["lz4.h", "lz4hc.h", "lz4frame.h", "lz4frame_static.h", "lz4file.h"],
  licenseFile: "lib/LICENSE",
  staticKeywords: ["LZ4_FORCE_INLINE"],
  // The headers are included once, so the .c files can't enable the static
  // parts one by one. XXH_NAMESPACE is what upstream's makefile sets, so that
  // another copy of xxhash in the program doesn't clash.
  defines: `#ifndef LZ4_STATIC_LINKING_ONLY
#define LZ4_STATIC_LINKING_ONLY
#endif
#ifndef LZ4_HC_STATIC_LINKING_ONLY
#define LZ4_HC_STATIC_LINKING_ONLY
#endif
#ifndef LZ4F_STATIC_LINKING_ONLY
#define LZ4F_STATIC_LINKING_ONLY
#endif
#ifndef XXH_STATIC_LINKING_ONLY
#define XXH_STATIC_LINKING_ONLY
#endif
#ifndef XXH_NAMESPACE
#define XXH_NAMESPACE LZ4_
#endif
#ifndef LZ4_DISABLE_DEPRECATE_WARNINGS
#define LZ4_DISABLE_DEPRECATE_WARNINGS
#endif
#ifdef _WIN32
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#endif
`,
});

updateVersions(LIB, URL, tag, version, commit);
buildAndRunTest(LIB, OUTPUT);
