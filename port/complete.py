#!/usr/bin/env python3
"""Completeness and sloppiness of one translated file, by machine.

Usage: python3 port/complete.py <entry> [header|body] [--root DIR] [--json]
  <entry> is a manifest entry: its id (sim/math/prng), its source path or one of its target paths.
  Exit 0: passed. Exit 1: findings, one per line as `rule: text`. Exit 2: the call itself was wrong.

What is compared (TypeScript source against the C++ header, and at `body` against header and body together):
  names        every exported name of the source is declared in the header, as the kind it has in the source;
               every field of an exported interface, every enum member, every parameter name is there
  interface    the header declares no function the source does not export; the body defines nothing with external
               linkage that the header does not declare
  placeholder  no marker of unfinished work that the source does not have itself
  functions    every function of the source has a body in the target
  constant     no function that only returns a constant (or is empty) where the source computes
  structure    per function: branches, loops and length of the target are not far below the source's
  uses         every imported name and every own function a source function calls is used by its translation
  numbers      every numeric literal of the source is in the target
  strings      every string literal of the source is in the target, as a string or as a name
  comments     every comment of the source is carried over
  copies       no block repeated in the target that is not repeated in the source
  length       the target as a whole is not far shorter than the source
  tests        (test files) each kind of assertion as often as in the source, every test name character for character,
               as many places that make a test

It reads both languages with one small lexer and never runs a compiler, so it takes milliseconds and runs anywhere.
The thresholds are the constants below; each finding names its rule, so a threshold that proves wrong on real
files is changed in one place.
"""
import json, os, re, sys

MIN_FUNCTION_LENGTH = 0.6    # target tokens of a function body / source tokens, below this it is "left out"
MIN_FUNCTION_BRANCHES = 0.6  # the same for branches and loops
MIN_FILE_LENGTH = 0.6        # all target code tokens / all source code tokens
MIN_COMMENT_MATCH = 0.8      # share of a source comment's word triples that must be found in the target's comments
COPY_WINDOW = 40             # tokens; a window this long occurring twice is a repeated block
COPY_ALLOWED = 20            # repeated windows the target may have beyond the source's
IGNORED_NUMBERS = {0.0, 1.0}  # `>>> 0`, `| 0`, `+= 1` and `i++` are written differently in C++
TYPEOF_STRINGS = {"number", "string", "object", "undefined", "function", "boolean", "bigint", "symbol"}
MARKERS = [r"\bTODO\b", r"\bFIXME\b", r"\bXXX\b", r"\bHACK\b", r"\bplaceholder\b", r"\bnot\s+(?:yet\s+)?implemented\b",
           r"\bunimplemented\b", r"\bstub(?:bed)?\b", r"\bfor\s+now\b", r"\bsimplified\b", r"\bomitted\b",
           r"\belided\b", r"\bleft\s+(?:out|as)\b", r"\brest\s+of\s+the\b", r"\bin\s+a\s+real\b", r"\bdummy\b",
           r"\bsame\s+as\s+(?:above|before)\b", r"\bet\s*cetera\b", r"\betc\.", r"\bimplement\s+(?:this|later|here)\b",
           r"\bto\s+be\s+(?:done|implemented|translated)\b", r"\.\.\.\s*(?:\*/|$)"]
DIRECTIVE = re.compile(r"eslint|@ts-|prettier-ignore|istanbul|c8 ignore|biome-ignore|NOLINT|clang-format|#region|#endregion")
BRANCH_WORDS = {"if", "for", "while", "switch", "case", "catch", "?", "&&", "||", "??", "?."}
TS_LOOP_METHODS = {"map", "filter", "forEach", "some", "every", "find", "findIndex", "reduce", "flatMap", "findLast"}
CPP_LOOP_CALLS = {"transform", "any_of", "all_of", "none_of", "find_if", "find_if_not", "accumulate", "for_each",
                  "copy_if", "count_if", "remove_if", "erase_if", "partition", "reduce"}
TS_KEYWORDS = set("""break case catch class const continue debugger default delete do else enum export extends false
 finally for function if import in instanceof new null return super switch this throw true try typeof var void while
 with as implements interface let package private protected public static yield any boolean constructor declare get
 module require number set string symbol type from of async await readonly keyof infer is never unknown undefined
 object bigint satisfies abstract override namespace""".split())
CPP_KEYWORDS = set("""alignas alignof and auto bool break case catch char class concept const consteval constexpr
 constinit const_cast continue decltype default delete do double dynamic_cast else enum explicit export extern false
 float for friend goto if inline int long mutable namespace new noexcept not nullptr operator or private protected
 public register reinterpret_cast requires return short signed sizeof static static_assert static_cast struct switch
 template this thread_local throw true try typedef typeid typename union unsigned using virtual void volatile while
 override final""".split())
MULTI = ["...", "=>", "::", "->", "?.", "??", "&&", "||"]


class Tok:
    __slots__ = ("kind", "text", "line", "col")

    def __init__(self, kind, text, line, col):
        self.kind, self.text, self.line, self.col = kind, text, line, col

    def __repr__(self):
        return f"{self.kind}:{self.text}@{self.line}"


def lex(text, lang):
    """Tokens (id, num, str, tpl, op) and comments [(line, text)] of TypeScript ("ts") or C++ ("cpp")."""
    toks, comments, i, n, line, line_start = [], [], 0, len(text), 1, 0
    ident = re.compile(r"[A-Za-z_$][A-Za-z0-9_$]*")
    number = re.compile(r"0[xX][0-9a-fA-F_']+|0[bB][01_']+|0[oO][0-7_']+|(?:\d[\d_']*)?\.?\d[\d_']*(?:[eE][+-]?\d+)?")
    suffix = re.compile(r"[uUlLfFnzZ]*")
    while i < n:
        c = text[i]
        if c == "\n":
            line += 1; line_start = i + 1; i += 1; continue
        if c in " \t\r\f\v":
            i += 1; continue
        col = i - line_start
        if text.startswith("//", i):
            j = text.find("\n", i); j = n if j < 0 else j
            comments.append((line, text[i + 2:j])); i = j; continue
        if text.startswith("/*", i):
            j = text.find("*/", i + 2); j = n - 2 if j < 0 else j
            comments.append((line, text[i + 2:j])); line += text.count("\n", i, j + 2)
            if "\n" in text[i:j + 2]: line_start = text.rfind("\n", i, j + 2) + 1
            i = j + 2; continue
        if lang == "cpp" and c == "#" and not text[line_start:i].strip():
            j = i
            while True:  # a preprocessor line, with continuations
                k = text.find("\n", j); k = n if k < 0 else k
                if k > 0 and text[k - 1] == "\\" and k < n: j = k + 1; line += 1; continue
                break
            toks.append(Tok("pp", text[i:k], line, col)); i = k; continue
        if lang == "cpp" and c == "R" and text.startswith('R"', i):
            m = re.match(r'R"([^(]*)\(', text[i:])
            if m:
                end = text.find(")" + m.group(1) + '"', i); end = n if end < 0 else end + len(m.group(1)) + 2
                toks.append(Tok("str", text[i + len(m.group(0)):end - len(m.group(1)) - 2], line, col))
                line += text.count("\n", i, end); i = end; continue
        if c in "\"'" or (c == "`" and lang == "ts"):
            j, buf = i + 1, []
            while j < n and text[j] != c:
                if text[j] == "\\" and j + 1 < n: buf.append(text[j:j + 2]); j += 2; continue
                if text[j] == "\n":
                    if c != "`": break
                    line += 1; line_start = j + 1
                buf.append(text[j]); j += 1
            s = "".join(buf)
            toks.append(Tok("tpl" if c == "`" else "str", s if c == "`" else unescape(s), line, col)); i = j + 1
            if c == "`":  # the expressions inside a template are code: lex them too
                for m in re.finditer(r"\$\{([^}]*)\}", s):
                    toks.extend(Tok(t.kind, t.text, line, col) for t in lex(m.group(1), "ts")[0])
            continue
        if lang == "ts" and c == "/" and _regex_allowed(toks):
            j, cls = i + 1, False
            while j < n and text[j] != "\n" and (cls or text[j] != "/"):
                if text[j] == "\\": j += 1
                elif text[j] == "[": cls = True
                elif text[j] == "]": cls = False
                j += 1
            if j < n and text[j] == "/":
                j += 1
                while j < n and text[j].isalpha(): j += 1
                toks.append(Tok("str", text[i:j], line, col)); i = j; continue
        m = ident.match(text, i)
        if m:
            toks.append(Tok("id", m.group(0), line, col)); i = m.end(); continue
        m = number.match(text, i)
        if m and m.group(0):
            j = suffix.match(text, m.end()).end()
            toks.append(Tok("num", text[i:m.end()], line, col)); i = j; continue
        for op in MULTI:
            if text.startswith(op, i):
                if op == "?." and i + 2 < n and text[i + 2].isdigit(): continue  # `a ?.5 : b`
                toks.append(Tok("op", op, line, col)); i += len(op); break
        else:
            toks.append(Tok("op", c, line, col)); i += 1
    return toks, comments


ESCAPES = {"n": "\n", "t": "\t", "r": "\r", "0": "\0", "b": "\b", "f": "\f", "v": "\v", "a": "\a"}


def unescape(text):
    """The value of a string literal: both languages write the same characters with different escapes."""
    def one(m):
        e = m.group(1)
        if e[0] in "xu": return chr(int(e.strip("xu{}"), 16))
        return ESCAPES.get(e, e)
    return re.sub(r"\\(x[0-9a-fA-F]{2}|u\{[0-9a-fA-F]+\}|u[0-9a-fA-F]{4}|.)", one, text, flags=re.S)


def _regex_allowed(toks):
    if not toks: return True
    t = toks[-1]
    if t.kind in ("num", "str", "tpl"): return False
    if t.kind == "id": return t.text in ("return", "typeof", "case", "in", "of", "void", "delete")
    return t.text in "(,=:[!&|?{};+-*%<>~^" or t.text in ("&&", "||", "??", "=>")


def number_value(text):
    t = text.replace("_", "").replace("'", "")
    try:
        if t[:2].lower() == "0x": return float(int(t[2:], 16))
        if t[:2].lower() == "0b": return float(int(t[2:], 2))
        if t[:2].lower() == "0o": return float(int(t[2:], 8))
        return float(t)
    except ValueError:
        return None


def match(toks, i):
    """Index of the token closing the bracket opened at i (or the last index)."""
    pairs = {"(": ")", "[": "]", "{": "}", "<": ">"}
    o = toks[i].text; c = pairs[o]; depth = 0
    for j in range(i, len(toks)):
        t = toks[j]
        if t.kind != "op": continue
        if o == "<" and t.text in ("(", "{"):  # an angle bracket never spans a body: it was a comparison
            k = match(toks, j)
            if k > j: return match_from(toks, k + 1, o, c, depth)
        if t.text == o: depth += 1
        elif t.text == c:
            depth -= 1
            if depth == 0: return j
        elif o == "<" and t.text in (";",): return i
    return len(toks) - 1


def match_from(toks, start, o, c, depth):
    j = start
    while j < len(toks):
        t = toks[j]
        if t.kind == "op":
            if t.text in ("(", "{", "[") and o == "<": j = match(toks, j)
            elif t.text == o: depth += 1
            elif t.text == c:
                depth -= 1
                if depth == 0: return j
        j += 1
    return len(toks) - 1


def skip_ts_type(toks, i):
    """Index after the TypeScript type that starts at i."""
    n = len(toks)
    while i < n:
        t = toks[i]
        if t.kind == "op" and t.text in ("|", "&") : i += 1; continue  # leading bar
        if t.kind == "op" and t.text in ("{", "[", "("):
            i = match(toks, i) + 1
            if i < n and toks[i].text == "=>": i += 1; continue
        elif t.kind == "op" and t.text == "<":  # generic function type
            i = match(toks, i) + 1; continue
        elif t.kind in ("id", "num", "str", "tpl") or (t.kind == "op" and t.text == "-"):
            if t.kind == "id" and t.text in ("typeof", "keyof", "readonly", "unique", "infer", "new", "asserts"):
                i += 1; continue
            i += 1
            while i + 1 < n and toks[i].text == "." and toks[i + 1].kind == "id": i += 2
            if i < n and toks[i].text == "<": i = match(toks, i) + 1
        else:
            return i
        while i + 1 < n and toks[i].text == "[" : i = match(toks, i) + 1
        if i < n and (toks[i].text in ("|", "&") or (toks[i].kind == "id" and toks[i].text in ("is", "extends"))):
            i += 1; continue
        if i < n and toks[i].text == "?" and toks[i].kind == "op":  # conditional type
            i = skip_ts_type(toks, i + 1)
            if i < n and toks[i].text == ":": i += 1; continue
        return i
    return i


class Fn:
    def __init__(self, name, body, line, exported=False, params=None, owner=None, expression=False):
        self.name, self.body, self.line, self.exported = name, body, line, exported
        self.params, self.owner, self.expression = params or [], owner, expression


def ts_params(toks, a, b):
    """Names of the parameters between the brackets at a and b."""
    names, i, depth = [], a + 1, 0
    expect = True
    while i < b:
        t = toks[i]
        if t.kind == "op" and t.text in ("(", "[", "{", "<"):
            if expect and t.text in ("{", "["): names.append(None)  # a destructured parameter has no one name
            i = match(toks, i) + 1; expect = False; continue
        if t.kind == "op" and t.text == ",": expect = True
        elif t.kind == "op" and t.text == ":":
            i = skip_ts_type(toks, i + 1); expect = False; continue
        elif expect and t.kind == "id" and t.text not in ("public", "private", "protected", "readonly", "this"):
            names.append(t.text); expect = False
        elif expect and t.kind == "id" and t.text == "this":
            expect = False; names.append("this")
        i += 1
    return [x for x in names if x != "this"]


def ts_function_at(toks, i, name, exported, owner=None):
    """A function whose parameter list opens at i: returns (Fn or None, index after it)."""
    if toks[i].text == "<": i = match(toks, i) + 1
    if i >= len(toks) or toks[i].text != "(": return None, i
    close = match(toks, i); params = ts_params(toks, i, close); j = close + 1
    if j < len(toks) and toks[j].text == ":": j = skip_ts_type(toks, j + 1)
    arrow = j < len(toks) and toks[j].text == "=>"
    if arrow: j += 1
    return ts_body(toks, j, arrow, name, exported, params, owner, toks[i].line)


def ts_body(toks, j, arrow, name, exported, params, owner, line):
    """The body that starts at j, in braces or (behind an arrow) as an expression: (Fn or None, index after it)."""
    if j < len(toks) and toks[j].text == "{":
        end = match(toks, j)
        return Fn(name, toks[j + 1:end], line, exported, params, owner), end + 1
    if arrow:  # expression body: up to the `;` or the next statement at column 0
        k = j
        while k < len(toks):
            t = toks[k]
            if t.kind == "op" and t.text in ("(", "[", "{"): k = match(toks, k) + 1; continue
            if t.kind == "op" and t.text in (";", ",", ")", "]", "}"): break
            if k > j and t.col == 0 and t.kind == "id" and t.text in TOP_WORDS: break
            k += 1
        return Fn(name, toks[j:k], line, exported, params, owner, expression=True), k
    return None, j  # an overload signature or a declaration without a body


TOP_WORDS = ("export", "const", "let", "function", "class", "interface", "type", "import", "enum")


class TsFile:
    def __init__(self, text):
        self.text = text
        self.toks, self.comments = lex(text, "ts")
        self.functions, self.exports, self.fields, self.reexports = [], {}, {}, []
        self.imports, self.import_types, self.import_paths = set(), set(), []
        self.type_strings, self.skip = set(), set()
        self.tests, self.expects = [], 0
        self._scan()

    def _export(self, kind, name):
        self.exports.setdefault(name, kind)

    def _scan(self):
        toks, n, i = self.toks, len(self.toks), 0
        while i < n:
            t = toks[i]; start = i; exported = False
            if t.kind == "id" and t.text == "import":
                i = self._import(i); continue
            if t.kind == "id" and t.text == "export":
                exported = True; i += 1
                if i < n and toks[i].text == "default": i += 1
                start = i - 1
                if i < n and toks[i].text in ("*", "{"):
                    i = self._reexport(i); self._skip_passed_on(start, i); continue
                if i < n and toks[i].text == "type" and i + 1 < n and toks[i + 1].text == "{":
                    i = self._reexport(i + 1); self._skip_passed_on(start, i); continue
            while i < n and toks[i].kind == "id" and toks[i].text in ("declare", "async", "abstract"): i += 1
            if i >= n: break
            t = toks[i]
            if t.kind == "id" and t.text == "function" :
                i += 1
                if i < n and toks[i].text == "*": i += 1
                name = toks[i].text if i < n and toks[i].kind == "id" else "default"
                if exported: self._export("function", name)
                fn, j = ts_function_at(toks, i + 1 if toks[i].kind == "id" else i, name, exported)
                if fn: self.functions.append(fn)
                i = max(j, i + 1); continue
            if t.kind == "id" and t.text in ("const", "let", "var") and i + 1 < n and toks[i + 1].kind == "id" and toks[i + 1].text != "enum":
                i = self._variable(i, exported); continue
            if t.kind == "id" and t.text == "const" and i + 1 < n and toks[i + 1].text == "enum": i += 1; t = toks[i]
            if t.kind == "id" and t.text in ("interface", "class", "enum", "type") and i + 1 < n and toks[i + 1].kind == "id":
                i = self._type(i, exported); continue
            if t.kind == "op" and t.text in ("(", "[", "{"):
                i = match(toks, i) + 1; continue
            i = max(i + 1, start + 1)

    def _import(self, i):
        toks, n = self.toks, len(self.toks); j = i + 1; names, type_only = [], False
        if j < n and toks[j].kind == "str":  # import "./x"
            self.skip.add(j); self.import_paths.append(toks[j].text); return j + 1
        if j < n and toks[j].text == "type": type_only = True; j += 1
        while j < n and not (toks[j].kind == "id" and toks[j].text == "from"):
            t = toks[j]
            if t.kind == "id" and t.text not in ("as", "type"):
                inline_type = toks[j - 1].kind == "id" and toks[j - 1].text == "type"
                if j + 1 < n and toks[j + 1].text == "as":  # the local name is the one after `as`
                    j += 2; t = toks[j]
                names.append((t.text, type_only or inline_type))
            elif t.kind == "str": break
            j += 1
        if j + 1 < n and toks[j + 1].kind == "str":
            self.skip.add(j + 1); self.import_paths.append(toks[j + 1].text); j += 2
            if j + 1 < n and toks[j].text in ("with", "assert") and toks[j + 1].text == "{": j = match(toks, j + 1) + 1
        for name, is_type in names:
            (self.import_types if is_type else self.imports).add(name)
        return j

    def _skip_passed_on(self, start, end):
        """`export { a } from "./x.ts"` is no code of this file: in C++ it is an include of the header."""
        if end - 1 < len(self.toks) and self.toks[end - 1].kind == "str":
            if end < len(self.toks) and self.toks[end].text == ";": end += 1
            self.skip.update(range(start, end))

    def _reexport(self, i):
        toks, n = self.toks, len(self.toks); names = []
        if toks[i].text == "{":
            close = match(toks, i); j = i + 1
            while j < close:
                if toks[j].kind == "id" and toks[j].text not in ("as", "type"):
                    name = toks[j].text
                    if j + 2 < close and toks[j + 1].text == "as": name = toks[j + 2].text; j += 2
                    names.append(name)
                j += 1
            i = close + 1
        else:
            i += 1
            if i + 1 < n and toks[i].text == "as": i += 2
        if i + 1 < n and toks[i].text == "from" and toks[i + 1].kind == "str":
            self.skip.add(i + 1); self.reexports.append((toks[i + 1].text, names)); return i + 2
        # `export { a }` of a name this file declares; a name it imported is passed on, and in C++ the header of
        # the declaring file carries it.
        for name in names:
            if name not in self.imports and name not in self.import_types: self._export("name", name)
        return i

    def _variable(self, i, exported):
        toks, n = self.toks, len(self.toks); name = toks[i + 1].text; j = i + 2
        if exported: self._export("const", name)
        if j < n and toks[j].text == ":": j = skip_ts_type(toks, j + 1)
        if j < n and toks[j].text == "=":
            j += 1
            while j < n and toks[j].kind == "id" and toks[j].text == "async": j += 1
            fn, end = None, j
            if j < n and toks[j].kind == "id" and toks[j].text == "function":
                k = j + 1
                if k < n and toks[k].text == "*": k += 1
                if k < n and toks[k].kind == "id": k += 1
                fn, end = ts_function_at(toks, k, name, exported)
            elif j < n and toks[j].text in ("(", "<") and self._is_arrow(j):
                fn, end = ts_function_at(toks, j, name, exported)
            elif j + 1 < n and toks[j].kind == "id" and toks[j + 1].text == "=>":  # x => ...
                fn, end = ts_body(toks, j + 2, True, name, exported, [toks[j].text], None, toks[j].line)
            if fn:
                self.functions.append(fn)
                if exported: self.exports[name] = "function"
                return end
        while j < n:  # to the end of the statement
            t = toks[j]
            if t.kind == "op" and t.text in ("(", "[", "{"): j = match(toks, j) + 1; continue
            if t.kind == "op" and t.text == ";": return j + 1
            if t.col == 0 and t.kind == "id" and t.line > toks[i].line and t.text in TOP_WORDS: return j
            j += 1
        return j

    def _is_arrow(self, j):
        toks = self.toks
        if toks[j].text == "<": j = match(toks, j) + 1
        if j >= len(toks) or toks[j].text != "(": return False
        k = match(toks, j) + 1
        if k < len(toks) and toks[k].text == ":": k = skip_ts_type(toks, k + 1)
        return k < len(toks) and toks[k].text == "=>"

    def _type(self, i, exported):
        toks, n = self.toks, len(self.toks); kind, name = toks[i].text, toks[i + 1].text; j = i + 2
        if exported: self._export(kind, name)
        if kind == "type":
            if j < n and toks[j].text == "<": j = match(toks, j) + 1
            if j < n and toks[j].text == "=":
                end = skip_ts_type(toks, j + 1)
                for k in range(j + 1, end):
                    if toks[k].kind in ("str", "num"): self.type_strings.add(k)
                if exported and j + 1 < n and toks[j + 1].text == "{" and match(toks, j + 1) + 1 >= end:
                    self.fields[name] = self._members(j + 1, match(toks, j + 1), "interface", name, False)
                return end
            return j
        if j < n and toks[j].text == "<": j = match(toks, j) + 1  # class X<T extends { tick: number }>: the brace is the constraint's
        while j < n and toks[j].text != "{": j += 1
        if j >= n: return j
        close = match(toks, j)
        members = self._members(j, close, kind, name, exported)
        if exported: self.fields[name] = members
        return close + 1

    def _members(self, a, b, kind, owner, exported):
        """Member names between the braces at a and b; a class's methods with bodies become functions."""
        toks, names, i = self.toks, [], a + 1
        while i < b:
            t = toks[i]
            if t.kind == "op" and t.text in (";", ","): i += 1; continue
            mods = set()
            while i < b and toks[i].kind == "id" and toks[i].text in ("public", "private", "protected", "readonly", "static", "abstract", "override", "async", "declare", "get", "set") and toks[i + 1].text not in ("(", ":", "?", "=", ";", "<"):
                mods.add(toks[i].text); i += 1
            t = toks[i]
            if t.kind == "op" and t.text == "[":  # index signature or computed name
                i = match(toks, i) + 1
            elif t.kind in ("id", "str", "num"):
                name = t.text; i += 1
                private = "private" in mods or name.startswith("#")
                if i < b and toks[i].text == "?" : i += 1
                if i < b and toks[i].text in ("(", "<"):
                    if kind == "class":
                        fn, end = ts_function_at(toks, i, owner if name == "constructor" else name, exported and not private, owner)
                        if fn: self.functions.append(fn)
                        if name != "constructor" and not private: names.append(name)
                        i = end; continue
                    names.append(name)
                    if toks[i].text == "<": i = match(toks, i) + 1
                    i = match(toks, i) + 1
                elif kind == "enum" or not private: names.append(name)
            elif t.kind == "op" and t.text == "#": i += 1; continue
            elif t.kind == "op" and t.text in ("(", "<"):  # call signature
                i = match(toks, i) + 1
            else: i += 1; continue
            if i < b and toks[i].text == ":" :
                end = skip_ts_type(toks, i + 1)
                for k in range(i + 1, min(end, b)):
                    if toks[k].kind in ("str", "num"): self.type_strings.add(k)
                i = end
            while i < b and not (toks[i].kind == "op" and toks[i].text in (";", ",")):  # an initialiser
                if toks[i].kind == "op" and toks[i].text in ("(", "[", "{"): i = match(toks, i) + 1; continue
                # `new Map<string, number>()`: the comma inside the type arguments ends no member.
                if toks[i].text == "<" and toks[i - 1].kind == "id" and toks[i - 2].text == "new": i = match(toks, i) + 1; continue
                if toks[i].line > toks[i - 1].line and toks[i - 1].text not in ("=", "+", "-", "*", "/", "|", "&", "?", ":", "=>", "."): break
                i += 1
        return names

    def scan_tests(self):
        toks = self.toks
        for i, t in enumerate(toks):
            if t.kind != "id": continue
            j = i + 1
            while j + 1 < len(toks) and toks[j].text == "." and toks[j + 1].kind == "id": j += 2
            if j >= len(toks) or toks[j].text != "(": continue
            if t.text in ("it", "test") and (i == 0 or toks[i - 1].text != ".") and j + 1 < len(toks) and toks[j + 1].kind in ("str", "tpl"):
                self.tests.append((toks[j + 1].text, t.line))
            elif t.text == "expect" and (i == 0 or toks[i - 1].text != "."):
                self.expects += 1

    def cast_types(self):
        """Indices of the tokens of the types after `as` and `satisfies` (`x as "outer" | "middle"`): a type, no values."""
        out = set()
        for k, t in enumerate(self.toks):
            if t.kind == "id" and t.text in ("as", "satisfies") and k > 0 and k not in self.skip:
                end = skip_ts_type(self.toks, k + 1)
                out.update(range(k + 1, end))
        return out

    def code_tokens(self):
        """Tokens that are the program: without imports and without declarations that only describe types."""
        return [t for k, t in enumerate(self.toks) if k not in self.skip]


class CppFile:
    def __init__(self, text):
        self.text = text
        self.toks, self.comments = lex(text, "cpp")
        self.includes = [m.group(1) for t in self.toks if t.kind == "pp" for m in [re.match(r'#\s*include\s*[<"]([^>"]+)[>"]', t.text)] if m]
        self.code = [t for t in self.toks if t.kind != "pp"]
        self.definitions, self.declarations, self.types = [], [], {}
        self._scan(self.code, 0, len(self.code), anonymous=False, owner=None)
        # The macros of native/base (CL_FIELDS, CL_ENUM, CL_TAG, ...) read like declarations and are none.
        self.declarations = [d for d in self.declarations if not d["name"].startswith("CL_")]

    def _scan(self, toks, a, b, anonymous, owner):
        i, seg = a, a
        while i < b:
            t = toks[i]
            if t.kind == "op" and t.text == ";":
                self._declaration(toks, seg, i, anonymous, owner); i += 1; seg = i; continue
            if t.kind == "op" and t.text == ":" and owner and i - seg == 1 and toks[seg].text in ("public", "private", "protected"):
                i += 1; seg = i; continue
            if t.kind == "op" and t.text in ("(", "["):
                i = match(toks, i) + 1; continue
            if t.kind == "op" and t.text == "<" and i > seg and toks[i - 1].kind == "id" and toks[i - 1].text == "template":
                i = match(toks, i) + 1; continue
            if t.kind == "op" and t.text == "{":
                close = match(toks, i); head = toks[seg:i]; words = [h.text for h in head if h.kind == "id"]
                has_paren = any(h.text == "(" for h in head)
                if "namespace" in words and not has_paren:
                    name = [h.text for h in head if h.kind == "id" and h.text not in ("namespace", "inline")]
                    self._scan(toks, i + 1, close, anonymous or not name, owner)
                elif "extern" in words and not has_paren:
                    self._scan(toks, i + 1, close, anonymous, owner)
                elif not has_paren and any(w in words for w in ("struct", "class", "union", "enum")) and not any(h.text == "=" for h in head):
                    kind = next(w for w in words if w in ("struct", "class", "union", "enum"))
                    after = [h.text for h in head[max(k for k, h in enumerate(head) if h.text == kind) + 1:] if h.kind == "id" and h.text not in ("class", "struct", "final")]
                    name = after[0] if after else None
                    if name:
                        members = self.types.setdefault(name, [])
                        if kind == "enum":
                            members.extend(toks[k].text for k in range(i + 1, close) if toks[k].kind == "id" and toks[k - 1].text in ("{", ","))
                        else:
                            self._scan(toks, i + 1, close, anonymous, name)
                    # a definition of a variable right behind the type (`struct X {...} x;`) is not followed up
                    i = close + 1
                    if i < b and toks[i].text == ";": i += 1
                    seg = i; continue
                elif has_paren and not any(h.text == "=" for h in head[:next(k for k, h in enumerate(head) if h.text == "(")]):
                    name, qualifier, static, params = self._signature(head)
                    if name:
                        self.definitions.append(dict(name=name, owner=qualifier or owner, body=toks[i + 1:close], line=t.line, params=params,
                                                     internal=anonymous or static, in_class=owner is not None))
                        if owner: self.types.setdefault(owner, []).append(name)
                else:  # an initialiser: `T x = {...};` or `T x{...};`
                    i = close + 1; continue
                i = close + 1
                if "namespace" not in words and i < b and toks[i].text == ";": i += 1
                seg = i; continue
            i += 1

    def _signature(self, head):
        """(name, class qualifier, static or inline, parameter names) of a function head."""
        depth = 0
        for k, h in enumerate(head):
            if h.kind == "op" and h.text == "<" and k > 0 and head[k - 1].text == "template":
                continue
            if h.kind == "op" and h.text == "(" and k > 0:
                p = head[k - 1]
                if p.kind == "id" and p.text not in CPP_KEYWORDS | {"noexcept", "requires", "decltype", "alignas"}:
                    qualifier = head[k - 3].text if k >= 3 and head[k - 2].text == "::" and head[k - 3].kind == "id" else None
                    if qualifier is None and k >= 3 and head[k - 2].text == "::" and head[k - 3].text == ">":  # Class<T>::f
                        q = k - 3
                        while q > 0 and head[q].text != "<": q -= 1
                        qualifier = head[q - 1].text if q > 0 else None
                    words = [x.text for x in head[:k] if x.kind == "id"]
                    close = _close(head, k)
                    return p.text, qualifier, "static" in words, cpp_params(head, k, close)
                if p.kind == "id" and p.text == "operator" or (k >= 2 and head[k - 2].text == "operator"):
                    return "operator", None, False, []
                if p.kind == "op" and k >= 2 and any(x.text == "operator" for x in head[max(0, k - 4):k]):
                    return "operator", None, False, []
        return None, None, False, []

    def _declaration(self, toks, a, b, anonymous, owner):
        head = toks[a:b]
        if not head: return
        words = [h.text for h in head if h.kind == "id"]
        if words[:1] == ["using"] or "typedef" in words or "friend" in words or "static_assert" in words:
            if words[:1] == ["using"] and len(words) > 1 and any(h.text == "=" for h in head): self.types.setdefault(words[1], [])
            return
        paren = next((k for k, h in enumerate(head) if h.text == "("), None)
        equals = next((k for k, h in enumerate(head) if h.kind == "op" and h.text == "="), None)
        if words[:1] in (["struct"], ["class"], ["enum"]) and paren is None and equals is None:
            return  # a forward declaration
        if paren is not None and (equals is None or equals > paren):
            name, qualifier, static, params = self._signature(head)
            if name and not (head[paren - 1].kind == "id" and paren >= 2 and head[paren - 2].kind == "id" and _looks_like_variable(head, paren)):
                self.declarations.append(dict(name=name, owner=qualifier or owner, params=params, line=head[0].line, internal=anonymous or static, in_class=owner is not None))
                if owner: self.types.setdefault(owner, []).append(name)
                return
        # a variable or a field: the name is the identifier before `=`, `{`, `[` or the end
        stop = equals if equals is not None else len(head)
        k = stop - 1
        while k >= 0 and head[k].kind == "op" and head[k].text == "]":
            while k >= 0 and head[k].text != "[": k -= 1
            k -= 1
        if k >= 0 and head[k].kind == "id":
            (self.types.setdefault(owner, []) if owner else self.types.setdefault(None, [])).append(head[k].text)


def _close(head, k):
    depth = 0
    for j in range(k, len(head)):
        if head[j].kind != "op": continue
        if head[j].text == "(": depth += 1
        elif head[j].text == ")":
            depth -= 1
            if depth == 0: return j
    return len(head) - 1


def _looks_like_variable(head, paren):
    """`T name(args);` with literal arguments is a variable, not a function declaration."""
    close = _close(head, paren); inner = head[paren + 1:close]
    return bool(inner) and all(t.kind in ("num", "str") or t.text in (",", "-") for t in inner)


def cpp_params(head, a, b):
    names, i, last, depth = [], a + 1, None, 0
    start = i
    while i <= b:
        t = head[i]
        if i == b or (t.kind == "op" and t.text == "," and depth == 0):
            if last and i > start: names.append(last)
            last, start = None, i + 1
        elif t.kind == "op" and t.text in ("(", "[", "{", "<"): depth += 1
        elif t.kind == "op" and t.text in (")", "]", "}", ">"): depth -= 1
        elif t.kind == "op" and t.text == "=" and depth == 0:  # a default value: the name is before it
            if last: names.append(last)
            last = None
            while i < b and not (head[i].kind == "op" and head[i].text == "," and depth == 0):
                if head[i].kind == "op" and head[i].text in ("(", "[", "{", "<"): depth += 1
                elif head[i].kind == "op" and head[i].text in (")", "]", "}", ">"): depth -= 1
                i += 1
            start = i + 1; continue
        elif t.kind == "id" and depth == 0 and t.text not in CPP_KEYWORDS: last = t.text
        i += 1
    return names


# ---- measures on a function body ------------------------------------------------------------------------------------

def branches(body, lang):
    count = 0
    for k, t in enumerate(body):
        if t.text in BRANCH_WORDS and t.kind in ("id", "op"): count += 1
        elif t.kind == "id" and k > 0 and k + 1 < len(body) and body[k + 1].text == "(":
            if lang == "ts" and t.text in TS_LOOP_METHODS and body[k - 1].text in (".", "?."): count += 1
            if lang == "cpp" and t.text in CPP_LOOP_CALLS and body[k - 1].text == "::": count += 1
            # The list methods keep their names here, and `??`, `?.` and narrowing are written with these calls.
            if lang == "cpp" and (t.text in TS_LOOP_METHODS or t.text in ("orElse", "has", "tryAs", "is", "get")) and body[k - 1].text in (".", "->"): count += 1
    return count


def statements(body):
    count, i = 0, 0
    while i < len(body):
        t = body[i]
        if t.kind == "op" and t.text in ("(", "["): i = match(body, i) + 1; continue
        if t.kind == "op" and t.text == "{": count += 1; i = match(body, i) + 1; continue
        if t.kind == "op" and t.text == ";": count += 1
        i += 1
    return count


CONSTANT_WORDS = {"return", "true", "false", "null", "undefined", "nullptr", "nullopt", "std", "void", "static_cast",
                  "double", "int", "bool", "float", "string", "string_view", "uint32_t", "int32_t", "size_t", "NaN", "Infinity"}


def only_a_constant(body, params):
    """True for a body that is empty or returns a literal, apart from statements that only silence unused names."""
    rest, i = [], 0
    while i < len(body):  # drop `(void)x;` and `static_cast<void>(x);`
        if body[i].text == "(" and i + 4 < len(body) and body[i + 1].text == "void" and body[i + 2].text == ")" and body[i + 4].text == ";":
            i += 5; continue
        if body[i].text == "static_cast" and i + 8 <= len(body) and body[i + 2].text == "void" and body[i + 7].text == ";":
            i += 8; continue
        rest.append(body[i]); i += 1
    if statements(rest) > 1: return False
    return all(t.kind in ("num", "str", "op") or t.text in CONSTANT_WORDS for t in rest if not (t.kind == "op" and t.text in "(){};,<>:-"))


def identifiers(body):
    return {t.text for t in body if t.kind == "id"}


def calls(body):
    return {t.text for k, t in enumerate(body) if t.kind == "id" and k + 1 < len(body) and body[k + 1].text == "(" and (k == 0 or body[k - 1].text not in (".", "?."))}


def nested_functions(body):
    """The functions a TypeScript body declares inside itself: declarations, methods of an object it builds, and
    arrows with a block that are given a name."""
    found = []
    for k, t in enumerate(body):
        if t.kind != "id" or k + 1 >= len(body): continue
        fn = None
        if t.text == "function" and body[k + 1].kind == "id" and k + 2 < len(body):
            fn, _ = ts_function_at(body, k + 2, body[k + 1].text, False)
        elif body[k + 1].text == "(" and t.text not in TS_KEYWORDS and k > 0 and body[k - 1].text in (",", "{", "async", "get", "set"):
            fn, _ = ts_function_at(body, k + 1, t.text, False)
            if fn and fn.expression: fn = None
        elif body[k + 1].text == "=" and k > 0 and body[k - 1].text in ("const", "let") and k + 2 < len(body) and body[k + 2].text == "(":
            j = match(body, k + 2) + 1
            if j < len(body) and body[j].text == ":": j = skip_ts_type(body, j + 1)
            if j + 1 < len(body) and body[j].text == "=>" and body[j + 1].text == "{": fn, _ = ts_function_at(body, k + 2, t.text, False)
        if fn: found.append(fn)
    return found


def squash(name):
    return re.sub(r"[^a-z0-9]", "", name.lower())


def words(text):
    return re.findall(r"[a-z0-9]+", text.lower())


def comment_units(comments):
    """Comments as units: consecutive `//` lines belong together. Directives for tools are not comments."""
    units, last_line = [], None
    for line, text in comments:
        if DIRECTIVE.search(text): continue
        body = re.sub(r"(?m)^\s*\*+ ?", "", text).strip()
        if not body: continue
        if units and last_line is not None and line == last_line + 1 and "\n" not in text: units[-1] = (units[-1][0], units[-1][1] + " " + body)
        else: units.append((line, body))
        last_line = line + text.count("\n")
    return units


def triples(ws):
    return {tuple(ws[k:k + 3]) for k in range(len(ws) - 2)}


def repeated_windows(toks, window=COPY_WINDOW, need=3):
    seen, repeated = set(), 0
    texts = [t.text for t in toks]
    ends = [0]
    for t in texts: ends.append(ends[-1] + (t == ";"))
    for k in range(len(texts) - window + 1):
        # A copied block is statements. The typed parameter lists and field lists of C++ repeat by their form
        # (`[=](base::Ref<Rt> rt, base::Ref<CNode> n, ...)` once per block of a file) and are no copies.
        if ends[k + window] - ends[k] < need: continue
        w = hash(tuple(texts[k:k + window]))
        if w in seen: repeated += 1
        seen.add(w)
    return repeated


# ---- the manifest ---------------------------------------------------------------------------------------------------

def entry_id(entry):
    return os.path.splitext(entry["target"][0])[0][len("native/"):]


def load_manifest(root):
    return json.load(open(os.path.join(root, "port/manifest.json")))["entries"]


def find_entry(entries, key):
    key = key.strip()
    wanted = key[len("native/"):] if key.startswith("native/") else key
    for e in entries:
        if key == e["source"] or key in e["target"] or wanted == entry_id(e) or os.path.splitext(wanted)[0] == entry_id(e): return e
    raise SystemExit(f"no manifest entry for {key!r}")


def header_of(source_entry_path, entries_by_source):
    e = entries_by_source.get(source_entry_path)
    return e["target"][0][len("native/"):] if e and e["kind"] == "source" else None


def resolve_use(entry, use):
    """The repository path a `uses` of the manifest or an import specifier of the source points to."""
    if use.startswith(("packages/", "content/")): return use
    if use.startswith("@cyberlane/"):
        parts = use.split("/")
        return f"packages/{parts[1]}/src/" + ("/".join(parts[2:]) if len(parts) > 2 else "index.ts")
    return os.path.normpath(os.path.join(os.path.dirname(entry["source"]), use))


RENAMED = {}


def renamed_as(name):
    """The names another file of the module writes `name` under (the manifest's `renames`): an import of it may be
    one of those. Filled by check() for the entry's module."""
    return RENAMED.get(name, set())


# ---- the checks -----------------------------------------------------------------------------------------------------

def check(entry, phase, root, entries=None):
    """Findings [(rule, text)] for one entry; an empty list is a pass."""
    entries = entries or load_manifest(root)
    by_source = {e["source"]: e for e in entries}
    RENAMED.clear()
    for e in entries:
        if e.get("module") == entry.get("module"):
            for old, new in e.get("renames", {}).items(): RENAMED.setdefault(old, set()).add(new)
    read = lambda p: open(os.path.join(root, p), errors="replace").read() if os.path.exists(os.path.join(root, p)) else None
    source_text = read(entry["source"])
    if source_text is None: return [("source", f"{entry['source']} does not exist")]
    command = re.match(r"packages/league/src/(cli/(\w+)|hunt/(calibrate))\.ts$", entry["source"])
    if command:
        # A league command (guide 4a): its `main` is `<name>Main(argv)`, and `process.argv.slice(2)` is `argv`; the
        # statement that starts `main` is left out.
        name = command.group(2) or "huntCalibrate"
        source_text = re.sub(r"\bfunction main\(", f"function {name}Main(", source_text)
        source_text = source_text.replace("process.argv.slice(2)", "argv")
    if entry["source"].startswith("packages/league/"):
        # `Number(process.hrtime.bigint() ...) / 1e9` is `(base::nowMs() ...) / 1000` (guide 4a).
        source_text = re.sub(r"(hrtime[^\n]*?)/ 1e9", r"\1/ 1000", source_text)
    src = TsFile(source_text)
    findings = []
    add = lambda rule, text: findings.append((rule, text))

    if entry["kind"] == "test":
        text = read(entry["target"][0])
        if text is None: return [("missing", f"{entry['target'][0]} was not written")]
        tgt = CppFile(text)
        general(src, [tgt], text, source_text, add, whole=True)
        tests(src, tgt, add)
        return findings

    header_text = read(entry["target"][0])
    if header_text is None: return [("missing", f"{entry['target'][0]} was not written")]
    header = CppFile(header_text)
    names(src, header, entry, by_source, add)
    if phase == "header":
        general(src, [header], header_text, source_text, add, whole=False)
        return findings
    body_text = read(entry["target"][1])
    if body_text is None: return [("missing", f"{entry['target'][1]} was not written")]
    body = CppFile(body_text)
    own = entry["target"][0][len("native/"):]
    if not any(inc == own or own.endswith("/" + inc) for inc in body.includes):
        add("interface", f"the body does not include its own header \"{own}\"")
    declared = {d["name"] for d in header.declarations} | {d["name"] for d in header.definitions}
    for d in body.definitions:
        if not d["internal"] and d["name"] not in declared and d["name"] != "operator" and d["name"] != "main":
            add("interface", f"line {d['line']}: `{d['name']}` is defined with external linkage but the header does not declare it; a function of this file that is not exported is `static`, a type is in an unnamed namespace")
    general(src, [header, body], header_text + "\n" + body_text, source_text, add, whole=True)
    functions(src, header, body, add, entry.get("renames", {}))
    return findings


def names(src, header, entry, by_source, add):
    idents = identifiers(header.code)
    declared_functions = {d["name"] for d in header.declarations} | {d["name"] for d in header.definitions}
    type_names = set(header.types) - {None}
    renames = entry.get("renames", {})
    for name, kind in src.exports.items():
        if name == "default": continue
        if name in renames:
            if name in idents: add("names", f"`{name}` is written `{renames[name]}` here: another file of the package exports the same name")
            name = renames[name]
        if name not in idents:
            add("names", f"exported {kind} `{name}` of the source is not declared in the header"); continue
        if kind == "function" and name not in declared_functions:
            add("names", f"exported function `{name}` is not declared as a function in the header")
        if kind in ("interface", "class", "enum") and name not in type_names:
            add("names", f"exported {kind} `{name}` is not declared as a struct, class or enum in the header")
    for owner, members in src.fields.items():
        if owner not in src.exports: continue
        have = set(header.types.get(owner, [])) | (idents if owner not in header.types else set())
        missing = [m for m in members if m not in have and squash(m) not in {squash(h) for h in have}]
        if missing: add("names", f"`{owner}` lacks the members of the source: {', '.join(missing)}")
    by_name = {}
    for d in header.declarations + header.definitions: by_name.setdefault(d["name"], []).append(d)
    for fn in src.functions:
        if not fn.exported or fn.name not in by_name: continue
        wanted = [p for p in fn.params if p and not p.startswith("_")]  # an unused parameter has no name here (the guide)
        # `maskArg` is the guide's form for a default that names another parameter.
        if not any(all(p in d["params"] or p + "Arg" in d["params"] or p + "_" in d["params"] for p in wanted) for d in by_name[fn.name]):
            add("names", f"`{fn.name}` is declared with parameters ({', '.join(by_name[fn.name][0]['params'])}), the source has ({', '.join(p or '{...}' for p in fn.params)})")
    source_functions = {fn.name: fn for fn in src.functions}
    source_names = identifiers(src.toks)
    renamed_to = set(renames.values())
    for d in header.declarations + header.definitions:
        if d["in_class"] or d["name"] == "operator" or d["owner"]: continue
        # A name the manifest renames (`searchTeamOf`), and the `<name>Main` of a league command (guide 4a), stand for a
        # name of the source.
        if d["name"] in renamed_to or (d["name"].endswith("Main") and d["name"] in source_functions and entry["source"].startswith("packages/league/")): continue
        fn = source_functions.get(d["name"])
        if fn is None and d["name"] not in source_names and d["name"] not in entry.get("renames", {}).values():  # a name written differently: the package has it twice
            add("interface", f"line {d['line']}: the header declares `{d['name']}`, which the source does not have")
        elif fn is not None and not fn.exported and fn.owner is None and d["name"] not in src.exports and not re.search(r"\bfunction\s+" + re.escape(d["name"]) + r"\s*<", src.text):
            # (a generic function is a template and lives in the header, also when only exported functions call it)
            add("interface", f"line {d['line']}: the header declares `{d['name']}`, which the source does not export")
    for path, _ in src.reexports:
        # Inside a circle of headers the order of the includes is decided by hand (port/guide.md, "Headers in a circle").
        if resolve_use(entry, path) in entry.get("circle", ()): continue
        target = header_of(resolve_use(entry, path), by_source)
        if target and not any(inc == target or target.endswith("/" + inc) or inc.endswith("/" + target) for inc in header.includes):
            add("names", f"the source re-exports \"{path}\"; the header does not include \"{target}\"")


def general(src, targets, target_text, source_text, add, whole):
    """Checks that hold for a header alone (whole=False: only what a header carries) and for the complete file."""
    target_comments = [c for t in targets for c in t.comments]
    target_comment_text = "\n".join(text for _, text in target_comments)
    source_comment_text = "\n".join(text for _, text in src.comments)
    for pattern in MARKERS:
        rx = re.compile(pattern, re.I | re.M)
        have, allowed = len(rx.findall(target_comment_text)), len(rx.findall(source_comment_text))
        if have > allowed * len(targets):  # a doc comment may stand in the header and above the definition
            line = next((ln for ln, text in target_comments if rx.search(text)), 0)
            add("placeholder", f"line {line}: a comment matches /{pattern}/ {have} time(s), the source {allowed}: unfinished work is not handed in")
    code = [t for target in targets for t in target.code]
    source_strings = {t.text for t in src.toks if t.kind in ("str", "tpl")}
    for k, t in enumerate(code):
        if t.kind == "str" and re.search(r"not\s+(yet\s+)?implemented|unimplemented|\bTODO\b|placeholder", t.text, re.I) and t.text not in source_strings:
            add("placeholder", f"line {t.line}: the string \"{t.text}\" stands in for code")
        if t.kind == "id" and t.text in ("abort", "unreachable", "__builtin_unreachable", "__builtin_trap") and k + 1 < len(code) and code[k + 1].text == "(" and "throw" not in identifiers(src.toks):
            add("placeholder", f"line {t.line}: `{t.text}()` where the source never throws")

    target_comment_words = words(target_comment_text)
    target_triples = triples(target_comment_words); target_word_text = " ".join(target_comment_words)
    lost = []
    for line, text in comment_units(src.comments):
        if not whole and not _belongs_in_header(src, line, text): continue
        ws = words(text)
        if len(ws) < 3:
            if " ".join(ws) not in target_word_text: lost.append((line, text))
            continue
        tr = triples(ws)
        if len(tr & target_triples) < MIN_COMMENT_MATCH * len(tr): lost.append((line, text))
    for line, text in lost[:12]:
        text = " ".join(text.split())
        add("comments", f"the comment at source line {line} is not carried over: \"{text[:110]}{'...' if len(text) > 110 else ''}\"")
    if len(lost) > 12: add("comments", f"{len(lost) - 12} more comments of the source are not carried over")

    if not whole: return
    target_numbers = {number_value(t.text) for t in code if t.kind == "num"}
    seen = set()
    for k, t in enumerate(src.toks):
        if t.kind != "num" or k in src.skip or k in src.type_strings: continue  # `tier: 1 | 2 | 3` is a type, not a value
        v = number_value(t.text)
        if v is None or v in IGNORED_NUMBERS or v in target_numbers or v in seen: continue
        seen.add(v); add("numbers", f"the number {t.text} (source line {t.line}) is not in the target")
    target_strings = {t.text for t in code if t.kind == "str"}
    # Adjacent literals are one string in C++; a string of the source may also be a part of a longer one.
    target_string_text = "".join(t.text if t.kind == "str" else "\0" for t in code)
    target_names = {squash(t.text) for t in code if t.kind == "id"}
    casts = src.cast_types()
    seen = set()
    for k, t in enumerate(src.toks):
        if t.kind != "str" or k in src.skip or k in casts or t.text in seen or not t.text.strip(): continue
        if k + 1 < len(src.toks) and src.toks[k + 1].text == "in": continue  # `"reason" in x` narrows: `x.is<...>()` here
        seen.add(t.text)
        if t.text in TYPEOF_STRINGS or t.text.startswith("/") or t.text in ("utf8", "utf-8"): continue  # readFileSync(p, "utf8") is base::readTextFile(p)
        if t.text in target_strings or t.text in target_string_text: continue
        if re.fullmatch(r"[\w.\- ]+", t.text) and squash(t.text) in target_names: continue  # became an enumerator or a name
        # ... or a part of one: `s.shape === "disc"` is `s.tryAs<DiscShape>()`, `type: "credits"` is `SimEventCredits`
        if re.fullmatch(r"[\w.\- ]+", t.text) and len(squash(t.text)) >= 3 and any(squash(t.text) in n for n in target_names): continue
        if len(squash(t.text)) < 2: continue
        add("strings", f"the string {json.dumps(t.text, ensure_ascii=False)} (source line {t.line}) is not in the target, neither as a string nor as a name")

    source_code = src.code_tokens()
    if len(source_code) >= 60 and len(code) < MIN_FILE_LENGTH * len(source_code):
        add("length", f"the target has {len(code)} tokens of code, the source {len(source_code)}: parts are left out")
    # The same statements are longer in C++ (typed parameters, `base::`, `->`): what the source repeats over 24 tokens
    # the target repeats over 40.
    in_source = repeated_windows(source_code, COPY_WINDOW * 3 // 5, 2)
    extra = repeated_windows(code) - in_source
    # Where the source repeats itself the translation repeats more windows per block (it is longer); the rule is for
    # a block written twice where the source has it once; the rest is left to a reader.
    if extra > COPY_ALLOWED + 6 * in_source:
        add("copies", f"the target repeats blocks of {COPY_WINDOW} tokens {extra} more times than the source does: write the block once")
    target_names_exact = identifiers(code)
    used = identifiers([t for k, t in enumerate(src.toks) if k not in src.skip])
    for name in sorted(src.imports & used):
        if name in NODE_NAMES: continue  # node's modules are native/base/host.h here  # node:test and node:assert are native/base/test.h
        if name not in target_names_exact and squash(name) not in target_names and not any(squash(n) in target_names for n in renamed_as(name)):
            add("uses", f"the source uses the imported `{name}`; the target never does")


def _belongs_in_header(src, line, text):
    """A comment directly above an exported declaration, or the comment that opens the file."""
    end = line + text.count("\n") + 1
    units = comment_units(src.comments)
    if units and units[0][0] == line and not any(t.line < line for t in src.toks): return True
    for k, t in enumerate(src.toks):
        if t.line < end: continue
        return t.col == 0 and t.kind == "id" and t.text == "export" and t.line - end <= 1
    return False


def _initialises(code, name):
    """True if the target defines a constructor `name(...) : member(value), ...`: its work is in the initialiser list."""
    for i in range(len(code) - 1):
        if code[i].text == name and code[i + 1].text == "(":
            k = match(code, i + 1)
            if i < k < len(code) - 1 and code[k + 1].text == ":": return True
    return False


def functions(src, header, body, add, renames=None):
    renames = renames or {}
    by_name = {}
    for d in header.definitions + body.definitions: by_name.setdefault(squash(d["name"]), []).append(d)
    code = header.code + body.code
    target_names = {squash(x) for x in identifiers(code)}
    all_target = [t for d in header.definitions + body.definitions for t in d["body"]]
    grouped = {}
    for fn in src.functions:
        grouped.setdefault(fn.name, []).append((fn, None))
        for inner in nested_functions(fn.body): grouped.setdefault(inner.name, []).append((inner, fn.name))
    own = set(grouped)
    for name, group in grouped.items():
        fns = [fn for fn, _ in group]; outer = group[0][1]
        source_body = [t for fn in fns for t in fn.body]
        line = fns[0].line
        where = f"`{name}`" + (f" inside `{outer}`" if outer else "")
        builds = any(nested_functions(fn.body) for fn in fns)
        written = renames.get(name, name)  # a name the package has twice is written differently here
        if squash(written) in by_name: target_body = [t for d in by_name[squash(written)] for t in d["body"]]
        else: target_body = _lambda(code, name)  # carried as a lambda that is given the same name
        if target_body is None:
            if squash(name) not in target_names or not outer:
                add("functions", f"function {where} (source line {line}) has no body in the target")
            continue
        source_constant = all(only_a_constant(fn.body, []) for fn in fns)
        if only_a_constant(target_body, []) and not source_constant and not builds and not _initialises(code, name):
            add("constant", f"{where} only returns a constant or is empty; the source (line {line}) computes"); continue
        if builds:
            # A function that builds functions (a closure, an object with methods) is written in C++ as a type with
            # members: its parts are checked by their names above, and it is measured against all bodies of the target.
            target_body = all_target
        s_len, t_len = len(source_body), len(target_body)
        if s_len >= 30 and t_len < MIN_FUNCTION_LENGTH * s_len:
            add("structure", f"{where}: {t_len} tokens against {s_len} in the source (line {line}): a part is left out")
        s_br, t_br = branches(source_body, "ts"), branches(target_body, "cpp")
        if s_br >= 3 and t_br < MIN_FUNCTION_BRANCHES * s_br:
            add("structure", f"{where}: {t_br} branches and loops against {s_br} in the source (line {line}): a part is left out")
        needed = (calls(source_body) & (src.imports | own)) - {name} - NODE_NAMES
        have = target_names if builds else {squash(h) for h in identifiers(target_body)}
        for callee in sorted(needed):
            if squash(callee) not in have and not any(squash(n) in have for n in renamed_as(callee)):
                add("uses", f"{where} calls `{callee}` in the source (line {line}); its translation does not")


def _lambda(code, name):
    for k, t in enumerate(code):
        if t.kind == "id" and t.text == name and k + 2 < len(code) and code[k + 1].text == "=" and code[k + 2].text == "[":
            j = match(code, k + 2) + 1
            while j < len(code) and code[j].text != "{":
                if code[j].text == "(": j = match(code, j)
                if code[j].text == ";": break
                j += 1
            if j < len(code) and code[j].text == "{": return code[j + 1:match(code, j)]
    return None


# What node's own modules give a file; here it is native/base/test.h and native/base/host.h under other names.
NODE_NAMES = {"assert", "test", "describe", "it", "before", "after", "readFileSync", "readdirSync", "statSync", "existsSync", "writeFileSync",
              "join", "dirname", "resolve", "fileURLToPath",
              # what the league took from Node: native/league/host.h (guide 4a)
              "mkdirSync", "appendFileSync", "renameSync", "availableParallelism", "spawn", "fork"}
ASSERT_KINDS = ("ok", "equal", "notEqual", "deepEqual", "notDeepEqual", "match", "doesNotMatch", "throws", "doesNotThrow", "fail")
ASSERT_ALIAS = {"strictEqual": "equal", "notStrictEqual": "notEqual", "deepStrictEqual": "deepEqual", "notDeepStrictEqual": "notDeepEqual",
                "rejects": "throws", "doesNotReject": "doesNotThrow"}


def _code_text(text):
    """Source text without comments; strings are kept (an assertion in a comment does not count, a name in a string does)."""
    out, i = [], 0
    while i < len(text):
        c, d = text[i], text[i + 1:i + 2]
        if c == "/" and d == "/":
            while i < len(text) and text[i] != "\n": i += 1
        elif c == "/" and d == "*":
            i = text.find("*/", i + 2); i = len(text) if i < 0 else i + 2
        elif c in "\"'`":
            start = i; i += 1
            while i < len(text) and text[i] != c: i += 2 if text[i] == "\\" else 1
            i += 1; out.append(text[start:i])
        else: out.append(c); i += 1
    return "".join(out)


def tests(src, tgt, add):
    """A translated test file is still its original: each kind of assertion as often as in the source, every test
    name in it character for character, as many places that make a test. (Which tests the program runs, in which
    order, is compared by port/check.sh with port/oracle/testnames/.) Counted on the lexer's tokens, so that text in
    strings, regular expressions and comments is never taken for a call.
    `test::frozen(...)` stands for an assertion that an object is frozen (Object.isFrozen, an assignment that must
    throw): nothing is frozen here, so it stands in place of one assertion of any kind."""
    ts, cpp = src.toks, tgt.code
    text_of = lambda toks, k: toks[k].text if 0 <= k < len(toks) else ""
    in_ts, in_cpp, ts_tests, cpp_tests, names = {}, {}, 0, 0, []
    for k, t in enumerate(ts):
        if t.kind != "id": continue
        before, after = text_of(ts, k - 1), text_of(ts, k + 1)
        if t.text == "assert" and before != ".":
            if after == "(": in_ts["ok"] = in_ts.get("ok", 0) + 1
            elif after == "." and text_of(ts, k + 3) == "(":
                kind = ASSERT_ALIAS.get(text_of(ts, k + 2), text_of(ts, k + 2)); in_ts[kind] = in_ts.get(kind, 0) + 1
        elif t.text in ("test", "it", "describe") and before not in (".", "::") and after == "(":
            if t.text != "describe": ts_tests += 1
            if k + 2 < len(ts) and ts[k + 2].kind in ("str", "tpl"): names.append(ts[k + 2])
    for k, t in enumerate(cpp):
        if t.kind != "id": continue
        if t.text == "CL_TEST" and text_of(cpp, k + 1) == "(": cpp_tests += 1
        elif t.text == "test" and text_of(cpp, k + 1) == "::" and text_of(cpp, k + 3) == "(" and text_of(cpp, k - 1) != "::":
            kind = text_of(cpp, k + 2)
            if kind == "add": cpp_tests += 1
            else: in_cpp[kind] = in_cpp.get(kind, 0) + 1
    frozen = in_cpp.pop("frozen", 0)
    short = 0
    for kind in sorted(set(in_ts) | set(in_cpp)):
        if kind not in ASSERT_KINDS: add("tests", f"assert.{kind} is not a kind of assertion native/base/test.h has")
        elif in_ts.get(kind, 0) > in_cpp.get(kind, 0) and frozen: short += in_ts[kind] - in_cpp.get(kind, 0)
        elif in_ts.get(kind, 0) != in_cpp.get(kind, 0):
            add("tests", f"assert.{kind}: {in_ts.get(kind, 0)} in the source, {in_cpp.get(kind, 0)} as test::{kind} in the target; no assertion is dropped, merged, added or turned into another kind")
    if short != frozen:
        add("tests", f"test::frozen stands {frozen} times in the target, but {short} assertions of the source have no counterpart of their kind: each test::frozen replaces exactly one assertion about a frozen object")
    carried = lambda text: text in tgt.text or text.replace("\\", "\\\\").replace('"', '\\"') in tgt.text
    for t in names:
        if t.kind == "tpl":
            for piece in re.split(r"\$\{[^}]*\}", t.text.strip("`")):
                if len(piece.strip()) >= 4 and not carried(piece): add("tests", f"the test name `{t.text}`: its piece \"{piece}\" is not in the target")
        elif not carried(t.text): add("tests", f"the test \"{t.text}\" is not in the target under that name")
    if ts_tests != cpp_tests: add("tests", f"the source calls test() in {ts_tests} places, the target has CL_TEST(...) and test::add(...) in {cpp_tests}")


def main(argv):
    args = [a for a in argv if not a.startswith("--")]
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    if "--root" in argv:
        root = os.path.abspath(argv[argv.index("--root") + 1]); args.remove(argv[argv.index("--root") + 1])
    if not args or (len(args) > 1 and args[1] not in ("header", "body")):
        print(__doc__.split("\n\n")[1], file=sys.stderr); return 2
    entries = load_manifest(root)
    entry = find_entry(entries, args[0])
    phase = args[1] if len(args) > 1 else "body"
    found = check(entry, phase, root, entries)
    if "--json" in argv: print(json.dumps({"entry": entry_id(entry), "phase": phase, "passed": not found, "findings": [{"rule": r, "text": t} for r, t in found]}, indent=1))
    else:
        for rule, text in found: print(f"{rule}: {text}")
        if not found: print(f"complete: {entry_id(entry)} {phase} passed")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
