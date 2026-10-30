// Shared code of the amalgamation scripts in cmd/.

import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { basename, join } from "node:path";

export const ROOT = join(import.meta.dir, "..");

export type Options = {
  lib: string;
  url: string;
  // Branch or tag, as named by refKind in the generated file's header.
  ref: string;
  refKind: "branch" | "tag";
  commit: string;
  version: string;
  // Directory of the .c files, relative to the repo.
  srcDir: string;
  // Directories searched for private headers, relative to the repo. Default: srcDir.
  includeDirs?: string[];
  // Relative to srcDir, in the order they are concatenated.
  cFiles: string[];
  // Name of the generated .c file.
  output: string;
  // Headers programs include. They stay separate files in dist/.
  publicHeaders: string[];
  // Copied to dist/, relative to the repo.
  licenseFile: string;
  // Goes before everything else in the generated .c file.
  defines?: string;
  // Headers that must come first, usually starting with the one that sets up the platform.
  firstHeaders?: string[];
  // System headers most files need. They go before the first .c file so that a
  // macro they define is not removed when that file's macros are restored.
  systemIncludes?: string;
  // Macros a .c file defines for itself that a system header, pulled in by an
  // earlier file, also defines.
  undefBeforeFile?: Record<string, string[]>;
  // Headers that must be inlined each time a .c file includes them, for example
  // because they are included inside a function or are templates.
  inlineHeaders?: string[];
  // Besides "static", macros that mark names as internal to a file.
  staticKeywords?: string[];
  // Identifiers that look like a function call in a declaration but aren't.
  attributes?: string[];
  // Changes a private header or .c file before it is used. The name is relative to its directory.
  transformSource?: (name: string, text: string) => string;
  // Changes a public header before it is written to dist/.
  transformHeader?: (name: string, text: string) => string;
};

let opts: Options;
const repoDir = (lib: string) => join(ROOT, ".work", lib);

// Finds the newest stable release among the tags matching the pattern, whose
// first group is the version. For example /^v(\d+(?:\.\d+)*)$/ for v1.2.3.
export function latestTag(url: string, pattern: RegExp): { tag: string; version: string } {
  const toParts = (v: string) => v.split(".").map(Number);
  const compare = (a: number[], b: number[]) => {
    for (let i = 0; i < Math.max(a.length, b.length); i++) {
      if ((a[i] ?? 0) !== (b[i] ?? 0)) return (a[i] ?? 0) - (b[i] ?? 0);
    }
    return 0;
  };
  const tags = run(["git", "ls-remote", "--tags", "--refs", url])
    .split("\n")
    .map((l) => l.match(/refs\/tags\/(.+)$/)?.[1]?.trim())
    .flatMap((tag) => {
      const version = tag?.match(pattern)?.[1];
      return tag && version ? [{ tag, version }] : [];
    });
  if (tags.length === 0) throw new Error(`no tags matching ${pattern} in ${url}`);
  return tags.sort((a, b) => compare(toParts(b.version), toParts(a.version)))[0];
}

// Clones the repo into .work/<lib>, or updates the clone. Returns the commit.
export function syncRepo(lib: string, url: string, ref: string): string {
  const repo = repoDir(lib);
  if (existsSync(repo)) {
    run(["git", "fetch", "--depth", "1", "origin", ref], repo);
    run(["git", "checkout", "--detach", "FETCH_HEAD"], repo);
  } else {
    mkdirSync(join(ROOT, ".work"), { recursive: true });
    run(["git", "clone", "--depth", "1", "--branch", ref, "--single-branch", url, repo]);
  }
  return run(["git", "rev-parse", "HEAD"], repo).trim();
}

export function updateVersions(lib: string, url: string, ref: string, version: string, commit: string) {
  const path = join(ROOT, "versions.txt");
  const header = "# library url ref version commit";
  const lines = existsSync(path) ? readSource(path).split("\n").filter(Boolean) : [header];
  lines[0] = header;
  const entry = `${lib} ${url} ${ref} ${version} ${commit}`;
  const idx = lines.findIndex((l) => l.startsWith(`${lib} `));
  if (idx >= 0) lines[idx] = entry;
  else lines.push(entry);
  writeFileSync(path, lines.join("\n") + "\n");
}

function readHeader(name: string): string | null {
  if (name === "config.h") {
    const config = join(import.meta.dir, `${opts.lib}-config.h`);
    return existsSync(config) ? readSource(config) : null;
  }
  for (const dir of opts.includeDirs ?? [opts.srcDir]) {
    const path = join(repoDir(opts.lib), dir, name);
    if (existsSync(path)) {
      const text = readSource(path);
      return opts.transformSource ? opts.transformSource(name, text) : text;
    }
  }
  return null;
}

function readCFile(file: string): string {
  const text = readSource(join(repoDir(opts.lib), opts.srcDir, file));
  return opts.transformSource ? opts.transformSource(file, text) : text;
}

export function run(cmd: string[], cwd = ROOT): string {
  const res = Bun.spawnSync({ cmd, cwd, stdout: "pipe", stderr: "pipe" });
  const out = res.stdout.toString() + res.stderr.toString();
  if (res.exitCode !== 0) {
    throw new Error(`${cmd.join(" ")} failed with exit code ${res.exitCode}\n${out}`);
  }
  return out;
}

export function readSource(path: string): string {
  return readFileSync(path, "utf8").replace(/\r\n/g, "\n");
}

const INCLUDE_RE = /^\s*#\s*include\s*"([^"]+)"/;

// Headers used by a single .c file are inlined there, the rest go to the prologue.
function findSharedHeaders(cFiles: string[]): Set<string> {
  const users = new Map<string, number>();
  for (const file of cFiles) {
    const seen = new Set<string>();
    const walk = (text: string) => {
      for (const line of text.split("\n")) {
        const name = line.match(INCLUDE_RE)?.[1];
        if (!name || seen.has(name)) continue;
        seen.add(name);
        const header = readHeader(name);
        if (header !== null) walk(header);
      }
    };
    walk(readCFile(file));
    for (const name of seen) users.set(name, (users.get(name) ?? 0) + 1);
  }
  return new Set([...users].filter(([name, count]) => count > 1 && !opts.inlineHeaders?.includes(basename(name))).map(([name]) => name));
}

class Prologue {
  out: string[] = [];
  done = new Set<string>();
  active = new Set<string>();

  // A header first reached under #if may be needed again under another
  // condition, so it can be added again until reached unconditionally.
  add(name: string, conditional = false) {
    if (this.done.has(name) || this.active.has(name)) return;
    if (opts.publicHeaders.includes(name)) {
      this.done.add(name);
      this.out.push(`#include "${name}"`);
      return;
    }
    const text = readHeader(name);
    if (text === null) return;
    if (!conditional) this.done.add(name);
    this.active.add(name);
    this.out.push(`/*** begin ${name} ***/`);
    const lines = text.split("\n");
    let depth = 0;
    let sawGuard = !hasIncludeGuard(lines);
    for (const line of lines) {
      if (/^\s*#\s*(if|ifdef|ifndef)\b/.test(line)) {
        if (sawGuard) depth++;
        sawGuard = true;
      } else if (/^\s*#\s*endif\b/.test(line)) {
        depth = Math.max(0, depth - 1);
      }
      const inc = line.match(INCLUDE_RE)?.[1];
      if (inc && (opts.publicHeaders.includes(inc) || readHeader(inc) !== null)) {
        this.add(inc, conditional || depth > 0);
      } else {
        this.out.push(line);
      }
    }
    this.out.push(`/*** end ${name} ***/`);
    this.active.delete(name);
  }
}

function hasIncludeGuard(lines: string[]): boolean {
  const directives = lines.filter((l) => /^\s*#/.test(l)).slice(0, 2);
  const name = directives[0]?.match(/^\s*#\s*ifndef\s+(\w+)/)?.[1];
  return !!name && new RegExp(`^\\s*#\\s*define\\s+${name}\\b`).test(directives[1] ?? "");
}

function expandCFile(file: string, shared: Set<string>): string {
  const inlined = new Set<string>();
  const expand = (text: string): string =>
    text
      .split("\n")
      .map((line) => {
        const name = line.match(INCLUDE_RE)?.[1];
        if (!name) return line;
        if (opts.publicHeaders.includes(name) || shared.has(name)) return "";
        if (inlined.has(name) && !opts.inlineHeaders?.includes(basename(name))) return "";
        const header = readHeader(name);
        if (header === null) return line;
        inlined.add(name);
        return expand(header);
      })
      .join("\n");
  return expand(readCFile(file));
}

type Token = { kind: "id" | "space" | "other"; text: string };

const TOKEN_RE =
  /\/\*[\s\S]*?\*\/|\/\/[^\n]*|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'|\\\n|->|[A-Za-z_]\w*|\.?\d[\w.]*|\s+|[\s\S]/g;

function tokenize(text: string): Token[] {
  const tokens: Token[] = [];
  for (const m of text.matchAll(TOKEN_RE)) {
    const t = m[0];
    if (/^[A-Za-z_]/.test(t)) tokens.push({ kind: "id", text: t });
    else if (/^(\s|\/\*|\/\/|\\\n)/.test(t)) tokens.push({ kind: "space", text: t });
    else tokens.push({ kind: "other", text: t });
  }
  return tokens;
}

const hasNewline = (t: Token) => t.kind === "space" && t.text.includes("\n") && !t.text.startsWith("\\") && !t.text.startsWith("/*");

// Splits off preprocessor lines, keeping only code plus the #if structure.
function codeTokens(tokens: Token[]): Token[] {
  const out: Token[] = [];
  let i = 0;
  let lineStart = true;
  while (i < tokens.length) {
    const t = tokens[i];
    if (lineStart && t.text === "#") {
      let line = "";
      while (i < tokens.length && !hasNewline(tokens[i])) line += tokens[i++].text;
      const directive = line.match(/^#\s*(if|ifdef|ifndef|elif|else|endif)\b/)?.[1];
      if (directive) out.push({ kind: "other", text: `#${directive}` });
      continue;
    }
    if (hasNewline(t)) lineStart = true;
    else if (t.kind !== "space") lineStart = false;
    if (t.kind !== "space") out.push(t);
    i++;
  }
  return out;
}

let ATTRIBUTE_RE = /^(__attribute__|__declspec|__LA_\w+)$/;

// Finds identifiers a .c file declares at file scope with internal linkage:
// static functions and variables, types, tags and enum constants.
function fileScopeSymbols(text: string): Set<string> {
  const syms = new Set<string>();
  const toks = codeTokens(tokenize(text));
  let stmt: string[] = [];
  let depth = 0;
  let parens = 0;
  let enumDepth = 0;
  let expectEnumConstant = false;
  let bodyKind: "aggregate" | "initializer" | "function" | null = null;
  const stack: { depth: number; parens: number }[] = [];

  const finish = () => {
    const isTypedef = stmt.includes("typedef");
    if (isTypedef || stmt.some((t) => t === "static" || opts.staticKeywords?.includes(t))) {
      let p = 0;
      const decls: string[][] = [[]];
      for (const t of stmt) {
        if (t === "(" || t === "[") p++;
        if (t === ")" || t === "]") p--;
        if (t === "," && p === 0) decls.push([]);
        else decls[decls.length - 1].push(t);
      }
      for (const d of decls) {
        // typedef struct { ... } __attribute__((packed)) name, also inside a macro.
        const name = isTypedef && d[d.length - 2] === ")" ? d[d.length - 1] : declaratorName(d);
        if (name) syms.add(name);
      }
    }
    stmt = [];
    bodyKind = null;
  };

  for (let i = 0; i < toks.length; i++) {
    const t = toks[i].text;
    if (t === "#if" || t === "#ifdef" || t === "#ifndef") {
      stack.push({ depth, parens });
      continue;
    }
    if (t === "#else" || t === "#elif") {
      const top = stack[stack.length - 1];
      if (top) {
        depth = top.depth;
        parens = top.parens;
      }
      continue;
    }
    if (t === "#endif") {
      stack.pop();
      continue;
    }
    if (t === "{") {
      if (depth === 0) {
        const n = stmt.length;
        const kw = n >= 2 && ["struct", "union", "enum"].includes(stmt[n - 2]) ? stmt[n - 2] : stmt[n - 1];
        const tag = n >= 2 && ["struct", "union", "enum"].includes(stmt[n - 2]) ? stmt[n - 1] : null;
        if (kw === "struct" || kw === "union" || kw === "enum") {
          if (tag) syms.add(tag);
          bodyKind = "aggregate";
          if (kw === "enum") {
            enumDepth = 1;
            expectEnumConstant = true;
          }
        } else if (stmt.includes("=")) {
          bodyKind = "initializer";
        } else {
          bodyKind = "function";
        }
      } else if (bodyKind === "aggregate") {
        // Tags and enum constants of nested types have file scope too.
        const prev = toks[i - 1]?.text;
        const prev2 = toks[i - 2]?.text;
        if (prev2 === "struct" || prev2 === "union" || prev2 === "enum") syms.add(prev);
        if (prev === "enum" || prev2 === "enum") {
          enumDepth = depth + 1;
          expectEnumConstant = true;
        }
      }
      depth++;
      continue;
    }
    if (t === "}") {
      depth--;
      if (depth < enumDepth) enumDepth = 0;
      if (depth === 0) {
        if (bodyKind === "function") {
          finish();
        } else {
          stmt.push("{}");
        }
      }
      continue;
    }
    if (depth > 0) {
      if (depth === enumDepth) {
        if (expectEnumConstant && toks[i].kind === "id") {
          syms.add(t);
          expectEnumConstant = false;
        } else if (t === "(") {
          parens++;
        } else if (t === ")") {
          parens--;
        } else if (t === "," && parens === 0) {
          expectEnumConstant = true;
        }
      }
      continue;
    }
    if (t === ";") {
      finish();
      continue;
    }
    stmt.push(t);
  }
  return syms;
}

function declaratorName(d: string[]): string | null {
  const isId = (s: string | undefined) => !!s && /^[A-Za-z_]\w*$/.test(s) && !ATTRIBUTE_RE.test(s);
  // Pointers to functions and arrays: (*name)
  for (let i = 0; i + 2 < d.length; i++) {
    if (d[i] === "(" && d[i + 1] === "*" && isId(d[i + 2])) return d[i + 2];
  }
  let end = d.length;
  for (let i = 0; i < d.length; i++) {
    if (d[i] === "=" || d[i] === "[") {
      end = i;
      break;
    }
    if (d[i] === "(") {
      // Skip attribute arguments, the name is what precedes the first real (.
      if (ATTRIBUTE_RE.test(d[i - 1] ?? "")) {
        let p = 0;
        for (; i < d.length; i++) {
          if (d[i] === "(") p++;
          if (d[i] === ")" && --p === 0) break;
        }
        continue;
      }
      end = i;
      break;
    }
  }
  const name = d[end - 1];
  return isId(name) && !["void", "int", "char", "long", "short", "unsigned", "signed", "static", "const", "inline", "__inline", "struct", "union", "enum", "{}"].includes(name) ? name : null;
}

// Prefixes the given symbols, leaving alone member accesses, struct members,
// strings, comments and preprocessor conditions.
function renameSymbols(text: string, syms: Set<string>, prefix: string): string {
  const tokens = tokenize(text);
  const out: string[] = [];
  const scopes: boolean[] = [];
  let lineStart = true;
  let directive = "";
  let directiveTokens = 0;
  const prev: string[] = [];
  for (let i = 0; i < tokens.length; i++) {
    const t = tokens[i];
    if (hasNewline(t)) {
      lineStart = true;
      directive = "";
      out.push(t.text);
      continue;
    }
    if (t.kind === "space") {
      out.push(t.text);
      continue;
    }
    if (lineStart && t.text === "#") {
      let j = i + 1;
      while (tokens[j]?.kind === "space" && !hasNewline(tokens[j])) j++;
      directive = tokens[j]?.text ?? "";
      directiveTokens = 0;
    }
    lineStart = false;
    let text = t.text;
    if (directive) {
      directiveTokens++;
      // #define bodies are code, everything else on a directive line is not.
      const isBody = directive === "define" && directiveTokens > 3;
      if (t.kind === "id" && isBody && syms.has(text) && prev[prev.length - 1] !== "." && prev[prev.length - 1] !== "->") {
        text = prefix + text;
      }
    } else {
      if (text === "{") {
        const p1 = prev[prev.length - 1];
        const p2 = prev[prev.length - 2];
        scopes.push(p1 === "struct" || p1 === "union" || p2 === "struct" || p2 === "union");
      } else if (text === "}") {
        scopes.pop();
      } else if (t.kind === "id" && syms.has(text)) {
        const before = prev[prev.length - 1];
        let j = i + 1;
        while (tokens[j]?.kind === "space") j++;
        const after = tokens[j]?.text;
        const isMemberAccess = before === "." || before === "->";
        const isMemberDecl = scopes[scopes.length - 1] === true && [";", "[", ":", ",", ")"].includes(after);
        if (!isMemberAccess && !isMemberDecl) text = prefix + text;
      }
    }
    out.push(text);
    prev.push(t.text);
    if (prev.length > 2) prev.shift();
  }
  return out.join("");
}

function macroNames(text: string): string[] {
  const names = new Set<string>();
  for (const m of text.matchAll(/^[ \t]*#[ \t]*(?:define|undef)[ \t]+(\w+)/gm)) names.add(m[1]);
  return [...names];
}

// Writes the amalgamation to dist/<lib>.
export function amalgamate(options: Options) {
  opts = options;
  ATTRIBUTE_RE = new RegExp(`^(__attribute__|__declspec|__LA_\\w+${(opts.attributes ?? []).map((a) => `|${a}`).join("")})$`);
  const { cFiles, lib } = opts;
  const dist = join(ROOT, "dist", lib);
  const shared = findSharedHeaders(cFiles);

  const prologue = new Prologue();
  for (const name of opts.firstHeaders ?? []) prologue.add(name);
  if (opts.systemIncludes) prologue.out.push(opts.systemIncludes);
  for (const file of cFiles) {
    for (const line of readCFile(file).split("\n")) {
      const name = line.match(INCLUDE_RE)?.[1];
      if (name && (shared.has(name) || opts.publicHeaders.includes(name))) prologue.add(name);
    }
  }

  const bodies = cFiles.map((file) => expandCFile(file, shared));
  const symsPerFile = bodies.map(fileScopeSymbols);
  const counts = new Map<string, number>();
  for (const syms of symsPerFile) {
    for (const s of syms) counts.set(s, (counts.get(s) ?? 0) + 1);
  }
  // Shared headers declare these names, for example the opaque struct tree.
  const prologueText = prologue.out.join("\n");
  for (const m of prologueText.matchAll(/\b(?:struct|union)\s+(\w+)/g)) counts.delete(m[1]);
  for (const name of macroNames(prologueText)) counts.delete(name);

  const parts: string[] = [
    `/*
 * Amalgamation of ${opts.url} (${opts.refKind} ${opts.ref})
 * version ${opts.version}, commit ${opts.commit}
 * Generated by cmd/${lib}.ts, do not edit. See ${basename(opts.licenseFile)} for the license.
 */
${opts.defines ?? ""}`,
    prologue.out.join("\n"),
  ];
  let renamed = 0;
  cFiles.forEach((file, i) => {
    const macros = macroNames(bodies[i]);
    const colliding = new Set([...symsPerFile[i]].filter((s) => counts.get(s)! > 1 && !macros.includes(s)));
    renamed += colliding.size;
    const prefix = basename(file, ".c").replace(/^archive_/, "") + "__";
    parts.push(`/*** begin ${file} ***/`);
    for (const m of macros) parts.push(`#pragma push_macro("${m}")`);
    for (const m of opts.undefBeforeFile?.[file] ?? []) parts.push(`#undef ${m}`);
    parts.push(renameSymbols(bodies[i], colliding, prefix));
    for (const m of macros.toReversed()) parts.push(`#pragma pop_macro("${m}")`);
    parts.push(`/*** end ${file} ***/\n`);
  });

  rmSync(dist, { recursive: true, force: true });
  mkdirSync(dist, { recursive: true });
  writeFileSync(join(dist, opts.output), parts.join("\n"));
  for (const name of opts.publicHeaders) {
    const text = readHeader(name);
    if (text === null) throw new Error(`public header ${name} not found`);
    writeFileSync(join(dist, name), opts.transformHeader ? opts.transformHeader(name, text) : text);
  }
  writeFileSync(join(dist, basename(opts.licenseFile)), readSource(join(repoDir(lib), opts.licenseFile)));
  console.log(`amalgamated ${cFiles.length} .c files, renamed ${renamed} colliding symbols`);
}

function findCompiler(): string {
  if (process.env.CC) return process.env.CC;
  if (process.platform !== "win32") return "cc";
  return Bun.which("cl") ? "cl" : "clang";
}

export type TestOptions = {
  // Name of the .c file in tests/<lib>, without extension. Default: test.
  name?: string;
  // Other libraries in dist/ to compile and link in, as [library, file].
  deps?: [string, string][];
  defines?: string[];
};

// Compiles tests/<lib>/<name>.c with dist/<lib>/<output>, and runs it with the
// fixtures directory and a temporary directory as arguments.
export function buildAndRunTest(lib: string, output: string, test: TestOptions = {}) {
  const name = test.name ?? "test";
  const tests = join(ROOT, "tests", lib);
  const build = join(ROOT, ".work", "build", lib, name);
  rmSync(build, { recursive: true, force: true });
  mkdirSync(build, { recursive: true });
  const cc = findCompiler();
  const exe = join(build, process.platform === "win32" ? `${name}.exe` : name);
  const dirs = [lib, ...(test.deps ?? []).map(([dep]) => dep)].map((d) => join(ROOT, "dist", d));
  const sources = [
    join(tests, `${name}.c`),
    join(ROOT, "dist", lib, output),
    ...(test.deps ?? []).map(([dep, file]) => join(ROOT, "dist", dep, file)),
  ];
  const defines = test.defines ?? [];
  const isCl = basename(cc).replace(/\.exe$/, "") === "cl";
  const cmd = isCl
    ? [cc, "/nologo", "/O2", "/W3", "/we4013", ...dirs.map((d) => `/I${d}`), ...defines.map((d) => `/D${d}`), ...sources, `/Fe:${exe}`]
    : [cc, "-O2", ...dirs.map((d) => `-I${d}`), ...defines.map((d) => `-D${d}`), ...sources, "-o", exe];
  console.log(`compiling ${lib}/${name} with ${cc}`);
  run(cmd, build);
  process.stdout.write(run([exe, join(tests, "fixtures"), build], build));
}
