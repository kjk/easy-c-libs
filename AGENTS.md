# easy-c-libs

Amalgamated versions of popular C/C++ libraries, so they are easy to use in other programs.

Amalgamation works like SQLite's: all `.c`/`.cpp` files are concatenated into one file and all `.h` files into as few as possible (one or two). The structure of the public `.h` files is preserved, so programs using a library don't change how they `#include` it.

## Layout

| Path | Contents | In git |
| --- | --- | --- |
| `cmd/<library>.ts` | Bun script that creates and tests the amalgamation | yes |
| `cmd/<library>-config.h` | Hand-written replacement for a generated `config.h`, if the library needs one | yes |
| `dist/<library>/` | Generated amalgamation. Don't edit, change the script instead | yes |
| `tests/<library>/` | Test program and its fixtures | yes |
| `versions.txt` | Library name, source URL, branch, version and commit of each amalgamation | yes |
| `.work/<library>/` | Clone of the original repo | no |
| `.work/build/<library>/` | Test build output | no |

Libraries so far:

- `libarchive-rar`: the `rar` branch of https://github.com/kjk/libarchive

## Running

```
bun cmd/libarchive-rar.ts
```

Set `CC` to choose the compiler. The default is `cl`, then `clang`, on Windows and `cc` elsewhere.

## What an amalgamation script does

1. Clones the original repo into `.work/<library>`, or fetches the latest version of it.
2. Writes the amalgamation to `dist/<library>`, including the library's license file.
3. Copies test fixtures from the original repo to `tests/<library>/fixtures`, if it uses any.
4. Updates the library's line in `versions.txt`.
5. Compiles `tests/<library>/test.c` with the amalgamated version and runs it. A failure at any step fails the script.

## Adding a library

- Name the script, `dist`, `tests` and `.work` directories the same, for example `cmd/foo.ts`, `dist/foo`, `tests/foo`.
- Start from the closest existing script. Move code to a shared module once a second script needs it.
- Tests must include the library's headers the way a real program does, and exercise the main features. Compiling is not enough, since a bad amalgamation can compile and misbehave.
- Dependencies stay off by default, so the amalgamation builds with no other libraries.
- Test on Windows and Linux. WSL has `gcc` and `clang`, but no `bun`, so there compile `dist/<library>/*.c` and the test by hand.

## Pitfalls when concatenating C

libarchive hits all of these, and `cmd/libarchive-rar.ts` shows how to handle them:

- **Colliding file-scope names.** Two `.c` files can each have a `static` function `cleanup`. Rename only the colliding names, per file. Skip `->x`, `.x` and struct members, and names declared in shared headers.
- **Nested struct tags.** A `struct` defined inside another `struct` still has file scope in C.
- **Leaking macros.** Wrap each `.c` file in `#pragma push_macro` / `pop_macro` for every macro it defines or undefines.
- **System macros lost on pop.** If a system header is first included inside a `.c` file that also defines one of its macros, `pop_macro` removes that macro and the include guard stops it coming back. Include such headers before the first `.c` file.
- **System macros leaking in.** A system header pulled in for one `.c` file can define a name another file defines for itself, for example `CTIME`. `#undef` it before that file.
- **Header order.** Headers used by several `.c` files go once at the top. Check that no `.c` file defines a macro those headers depend on.
- **DLL declarations.** Public headers may assume a DLL on Windows. Default them to a static build so programs need no extra defines.
