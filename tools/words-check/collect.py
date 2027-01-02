"""Collects the English texts from the sources: the literals in the lookup calls of native/client/words/say.h (say,
sayIn, sayFormat, sayCount, WORDS) and of CyberlaneWords.h (Say, SayIn, SayFormat, SayCount)."""
import pathlib, re

# Where interface texts are written. The declarations of the lookup itself and tests are no use of it.
ROOTS = ("native/client", "unreal/Cyberlane/Source")
SKIP = re.compile(r"(^|/)tests?/|[Tt]est\.cpp$|^native/client/words/|/CyberlaneWords\.h$|/Common/Words\.cpp$|^native/client/view/")
# Other things are called say too (a member of an object, a sound check): a source without one of these has no lookup.
USES = re.compile(r'#include "client/words/say\.h"|\bCyberlaneWords\b')
CALL = re.compile(r"(?<![A-Za-z0-9_>.])(?:(?:CyberlaneWords|cl::client)::)?(say|sayIn|sayFormat|sayCount|WORDS|Say|SayIn|SayFormat|SayCount)\s*\(")
LITERAL = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
ESCAPES = {"n": "\n", "t": "\t", '"': '"', "\\": "\\", "'": "'"}


class Use:
    """One text of the sources. key: the English (of a count: its form for many); one: the count's form for 1."""

    def __init__(self, key, context, one, area, where):
        self.key, self.context, self.one, self.area, self.where = key, context, one, area, where

    @property
    def count(self):
        return self.one is not None

    @property
    def keys(self):
        """The keys that satisfy it, the best first."""
        return [f"{self.key}|{self.context}", self.key] if self.context else [self.key]


def without_comments(text):
    """The source with its comments blanked: strings and line breaks stay where they are."""
    pattern = re.compile(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'|//[^\n]*|/\*.*?\*/', re.S)
    return pattern.sub(lambda m: m[0] if m[0][0] in "\"'" else re.sub(r"[^\n]", " ", m[0]), text)


def unescape(text):
    def one(m):
        if m[1] in ESCAPES:
            return ESCAPES[m[1]]
        return chr(int(m[1][1:], 16))
    return re.sub(r'\\(u[0-9A-Fa-f]{4}|.)', one, text)


def literal(text, at):
    """The string literal at `at` (neighbouring ones are one, as in C++), and where it ends; None when none stands there."""
    out, end = None, at
    while True:
        m = re.compile(r"\s*").match(text, end)
        lit = LITERAL.match(text, m.end())
        if not lit:
            return out, end
        out, end = (out or "") + unescape(lit[1]), lit.end()


def argument(text, at):
    """The argument of a call that starts at `at`: the source up to its comma or the bracket that ends the call."""
    depth, end = 0, at
    while end < len(text):
        if lit := LITERAL.match(text, end):
            end = lit.end()
            continue
        if text[end] in ")]}" or (text[end] == "," and depth == 0):
            if depth == 0:
                break
            depth -= 1
        elif text[end] in "([{":
            depth += 1
        end += 1
    return text[at:end]


def area(path):
    """The file of a language its texts go to: the source's folder, the same for the logic of a screen and its widgets."""
    m = re.match(r"native/client/([a-z]+)/", path) or re.match(r"unreal/Cyberlane/Source/CyberlaneUI/Private/([A-Za-z]+)/", path)
    return m[1].lower() if m else "game"


def uses(root):
    """Every text of the sources under `root`, in the order of its files, and what is wrong with the calls."""
    found, errors = [], []
    for folder in ROOTS:
        for path in sorted(pathlib.Path(root, folder).rglob("*")):
            name = path.relative_to(root).as_posix()
            if path.suffix not in (".cpp", ".h") or SKIP.search(name):
                continue
            text = without_comments(path.read_text(encoding="utf-8"))
            if not USES.search(text):
                continue
            for call in CALL.finditer(text):
                where = f"{name}:{text.count(chr(10), 0, call.start()) + 1}"
                kind, at = call[1].lower(), call.end()
                if kind in ("say", "sayformat", "words"):
                    # A choice between literals, or one glued to something, is looked up in the game under a text nobody
                    # collected: it would stay English without a word.
                    first = argument(text, at)
                    if LITERAL.search(first) and first[literal(first, 0)[1]:].strip():
                        errors.append(f"{where}: {call[1]} has its English inside a longer expression: write one call for each text"
                                      " (what only names or finds a text goes into a variable before the call)")
                        continue
                if kind == "saycount":
                    # The number and its decimals come first.
                    first = LITERAL.search(text, at)
                    stop = text.find(";", at)
                    at = first.start() if first and (stop < 0 or first.start() < stop) else at
                parts = []
                while True:
                    value, end = literal(text, at)
                    if value is None:
                        break
                    parts.append(value)
                    comma = re.compile(r"\s*,").match(text, end)
                    if not comma or len(parts) == {"sayin": 2, "saycount": 2}.get(kind, 1):
                        break
                    at = comma.end()
                needed = {"sayin": 2, "saycount": 2}.get(kind, 1)
                if len(parts) < needed:
                    # say(entry) of a table whose literals carry WORDS is right; the others need their literal.
                    if kind in ("sayin", "saycount") or (kind == "words"):
                        errors.append(f"{where}: {call[1]} needs its English as a literal in the call")
                    continue
                if kind == "sayin":
                    found.append(Use(parts[1], parts[0], None, area(name), where))
                elif kind == "saycount":
                    found.append(Use(parts[1], None, parts[0], area(name), where))
                else:
                    found.append(Use(parts[0], None, None, area(name), where))
    return found, errors
