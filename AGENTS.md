# easy-c-libs

Amalgamated versions of popular C/C++ libraries, so they are easy to use in other programs.

Amalgamation works like SQLite's: all `.c`/`.cpp` files are concatenated into one file and all `.h` files into as few as possible (one or two). The structure of the public `.h` files is preserved, so programs using a library don't change how they `#include` it.

## Layout

| Path | Contents | In git |
| --- | --- | --- |
| `cmd/<library>.ts` | Bun script that creates and tests the amalgamation | yes |
| `cmd/<library>-config.h` | Hand-written replacement for a generated `config.h`, if the library needs one | yes |
| `cmd/lib.ts` | Code shared by the scripts | yes |
| `dist/<library>/` | Generated amalgamation. Don't edit, change the script instead | yes |
| `docs/<library>.md` | How to compile the library and what its `#define` options do | yes |
| `tests/<library>/` | Test program and its fixtures | yes |
| `versions.txt` | Library name, source URL, ref, version and commit of each amalgamation | yes |
| `.work/<library>/` | Clone of the original repo | no |
| `.work/build/<library>/` | Test build output | no |

Libraries so far. Unless noted, each is the latest release, which the script looks up when it runs:

- `libarchive-rar`: the `rar` branch of https://github.com/kjk/libarchive
- `zlib`: https://github.com/madler/zlib. It also covers the gzip format, which is why there is no `gzip` here: GNU gzip is a program with no library.
- `zlib-ng`: https://github.com/zlib-ng/zlib-ng, its zlib compatible API. Programs use it or `zlib`, not both.
- `bzip2`: https://sourceware.org/git/bzip2.git
- `xz`: liblzma from https://github.com/tukaani-project/xz
- `lz4`: https://github.com/lz4/lz4
- `zstd`: https://github.com/facebook/zstd

## Running

```
bun cmd/libarchive-rar.ts
```

Set `CC` to choose the compiler. The default is `cl`, then `clang`, on Windows and `cc` elsewhere.

`cmd/libarchive-rar.ts` also tests with the compression libraries, so it needs their `dist` directories to be up to date. Run it after their scripts.

## What an amalgamation script does

1. Finds the latest release with `latestTag`, unless the library is pinned to a branch.
2. Clones the original repo into `.work/<library>`, or fetches that version.
3. Writes the amalgamation to `dist/<library>`, including the library's license file.
4. Copies test fixtures from the original repo to `tests/<library>/fixtures`, if it uses any.
5. Updates the library's line in `versions.txt`.
6. Compiles `tests/<library>/test.c` with the amalgamated version and runs it. A failure at any step fails the script.

## Adding a library

- Name the script, `dist`, `tests`, `docs` and `.work` directories and files the same, for example `cmd/foo.ts`, `dist/foo`, `tests/foo`, `docs/foo.md`.
- Use `latestTag` so the amalgamation is of a released version, not a development one.
- Start from the closest existing script, and use `cmd/lib.ts`. If upstream already supports a single-file build, follow it, as `cmd/zstd.ts` does.
- Tests must include the library's headers the way a real program does, and exercise the main features, including every part with its own source files. Prefer checking against data from outside the library, such as upstream's test files. Compiling is not enough, since a bad amalgamation can compile and misbehave.
- Dependencies stay off by default, so the amalgamation builds with no other libraries.
- Test with `cl` and `clang` on Windows, and with `gcc` and `clang` on Linux. WSL has those, but no `bun`, so there compile `dist/<library>/*.c` and the test by hand.
- Run the scripts of the other libraries afterwards if you changed `cmd/lib.ts`, and check that `git diff dist/` shows only what you expected.
- Add the library to the list above.
- Commit after adding each library, with its script, `dist`, `tests`, `docs` and `versions.txt` line together.

## Documenting a library

Every library with compilation `#define`s gets a `docs/<library>.md` in the same format as the existing ones:

- How to compile it: which files to add, the include path, and commands for `cl` and `cc`.
- Tables of the defines, grouped by purpose, with the effect of each. If some must also be set for the program using the library, not just for the amalgamation, add a column saying so.
- What is fixed by the amalgamation or not available in it, and what wasn't tested.

Document only what you verified. Compile with each define and run the test. Upstream's docs describe a normal build, and some options there don't work when everything is in one file, for example those that choose which files to compile. Either make such an option work or list it as not available.

## Pitfalls when concatenating C

libarchive and the other libraries hit all of these, and `cmd/` shows how to handle them:

- **Colliding file-scope names.** Two `.c` files can each have a `static` function `cleanup`. Rename only the colliding names, per file. Skip `->x`, `.x` and struct members, and names declared in shared headers.
- **Nested types.** A `struct` tag or enum constant defined inside another `struct` still has file scope in C.
- **Macros that mean static.** zlib's `local` and lz4's `LZ4_FORCE_INLINE` hide `static` from the scanner. List them in `staticKeywords`.
- **Leaking macros.** Wrap each `.c` file in `#pragma push_macro` / `pop_macro` for every macro it defines or undefines.
- **Clashing macros in shared headers.** These can't be isolated per file. Rename them in the files that use them, as `cmd/zlib.ts` does with `GZIP` in the `gz*` files. The same goes for shared headers that define the same type differently, like `lzma_lz_options` in `cmd/xz.ts`.
- **System macros lost on pop.** If a system header is first included inside a `.c` file that also defines one of its macros, `pop_macro` removes that macro and the include guard stops it coming back. Include such headers before the first `.c` file.
- **System macros leaking in.** A system header pulled in for one `.c` file can define a name another file defines for itself, for example `CTIME`. `#undef` it before that file.
- **Conditional includes.** A shared header goes to the top without the `#if` around its `#include` in the `.c` file. If it's for another platform, its macros then change what other files do, even though everything compiles. Remove such includes, as `cmd/zlib-ng.ts` does.
- **Files that need their own compiler flags.** SIMD files normally get flags like `-mavx2`. Use target pragmas around them, and order them so that a file comes before those calling its functions. See `cmd/zlib-ng.ts`. Headers without include guards, like `assert.h`, must not be included inside those pragmas.
- **Generated headers.** Some upstream headers only exist as `.in` templates. Generate them the way its build does.
- **Header order.** Headers used by several `.c` files go once at the top, which changes their order. A header with `#ifdef` on a macro from a later header silently loses code, and a `.c` file that defines a macro before including a header no longer affects it. Check for both, and fix them with `firstHeaders` or by defining the macro at the top, like `Z_ONCE` in `cmd/zlib.ts`.
- **Headers for one file at a time.** Headers included inside a function or configured differently by each includer go in `inlineHeaders`.
- **Implicit declarations.** Code lost to the above can still compile if the compiler accepts calling undeclared functions, as `cl` does by default. `cmd/lib.ts` makes that an error, and gcc 14 and later do too.
- **Symbols shared between libraries.** Check that the libraries link together. lz4 and zstd both contain xxhash, so each gets its own `XXH_NAMESPACE`.
- **DLL declarations.** Public headers may assume a DLL on Windows. Default them to a static build so programs need no extra defines.
- **Files only upstream's build system knows about.** Its build may define macros such as `NDEBUG` or `_LARGEFILE64_SOURCE`, or patch headers as zlib's `configure` does to `zconf.h`. Read it, and do the same.

When a test crashes on all compilers, check the test too. Run it with `-fsanitize=address,undefined` to find out where.
