#!/usr/bin/env python3
"""Checks the languages of the game (content/locales/) against the English texts of the sources.

    tools/words-check/check.py                     every language: errors, and how much is missing, outdated or unused
    tools/words-check/check.py --list [<code>]     the same with every text named
    tools/words-check/check.py --complete <code>   a missing text of this language is an error too
    tools/words-check/check.py --new <code>        makes content/locales/<code>/ with every text ready to be filled in
    tools/words-check/check.py --update <code>     adds what is missing to a language's files, with empty texts

Missing: no text for an English one; the game shows the English. Outdated: a text whose English was changed; the
nearest new one is named. Unused: a text whose English is gone. None of them fails the check: the English may change
without anybody who speaks the other languages at hand. Errors do, for with them a text cannot be shown: broken JSON, a
key that stands twice, wrong places in a pattern, a plural form missing or unknown to the language, a sign the fonts
do not have, two languages for one code, a language without its own name. The game reads by the same rules and leaves such a text out
(native/client/words/language.cpp). Exit code 0: no errors. 1: errors, one per line. content/locales/README.md is the guide
for translators.
"""
import argparse, difflib, json, pathlib, re, sys, unicodedata

import collect, fonts, plural

ROOT = pathlib.Path(__file__).resolve().parents[2]
CODE = re.compile(r"[a-z]{2,3}(-[A-Z][a-z]{3})?(-([A-Z]{2}|[0-9]{3}))?")
TABLE = re.compile(r"[a-z0-9-]{1,59}\.json")
PLACE = re.compile(r"\{([A-Za-z][A-Za-z0-9]{0,31})\}")
FACES = ("art/ui/fonts/inter/Inter-Regular.ttf", "art/ui/fonts/jetbrains-mono/JetBrainsMono-Regular.ttf")
LANGUAGE = "language.json"
# Whether every screen of the game goes through the lookup. Until then no language may be called complete: the game would
# show it by itself to everybody whose computer speaks it, with most of the screens still in English.
EVERY_SCREEN = False
LONGEST_TEXT, MOST_ENTRIES, MOST_LANGUAGES, LARGEST_TABLE = 4000, 20000, 64, 2 * 1024 * 1024
KNOWN = {"format", "name", "for", "complete", "plurals", "numbers", "capitals"}
# Control characters and the signs that turn the direction of the writing.
UNCLEAN = re.compile("[\x00-\x09\x0b-\x1f\x7f-\x9f\u061c\u200e\u200f\u2028-\u202e\u2066-\u2069\ufeff\ud800-\udfff]")


class Doubled(ValueError):
    pass


def load(path):
    """A JSON object of a file; ValueError with the reason when it is none, Doubled for a key that stands twice."""
    def pairs(items):
        out = {}
        for key, value in items:
            if key in out:
                raise Doubled(f'"{key}" stands twice')
            out[key] = value
        return out
    if path.stat().st_size > LARGEST_TABLE:
        raise ValueError("is too large")
    value = json.loads(path.read_bytes().decode("utf-8"), object_pairs_hook=pairs)
    if not isinstance(value, dict):
        raise ValueError("is no JSON object")
    return value


def shorten(text):
    return text if len(text) <= 70 else text[:67] + "..."


def common():
    """What languages.json knows: the common languages, and which languages and scripts the game's fonts cannot write."""
    return json.loads((pathlib.Path(__file__).parent / "languages.json").read_text(encoding="utf-8"))


def common_language(code):
    """What --new fills in for a code: that of the code, else of its language; None for a language that is not known."""
    known = common()["languages"]
    return known.get(code) or known.get(code.split("-")[0])


def cannot_be_written(code):
    """Whether the game's fonts lack the letters of a language, by its code: that of its script, if it names one, else its own."""
    language, *rest = code.split("-")
    script = rest[0] if rest and len(rest[0]) == 4 and rest[0].isalpha() else None
    return script not in ("Latn", "Cyrl", "Grek") if script else language in common()["withoutFont"]


class Checker:
    def __init__(self, root):
        self.root = pathlib.Path(root)
        self.home = self.root / "content/locales"
        self.uses, self.errors = collect.uses(self.root)
        self.wanted = {}  # every key that some place of the sources can use
        for use in self.uses:
            for key in use.keys:
                self.wanted.setdefault(key, use)
        for use in self.uses:
            if use.count and "n" not in PLACE.findall(use.key):
                self.errors.append(f"{use.where}: the English for many has no {{n}}")
            if "|" in use.key:
                self.errors.append(f"{use.where}: a text cannot have a | (it stands before the context of a key)")
            if self.wanted[use.key].count != use.count:
                self.errors.append(f'{use.where}: "{shorten(use.key)}" is a count here and a plain text at {self.wanted[use.key].where}')
        self.drawn = None

    def error(self, where, what):
        self.errors.append(f"{where}: {what}")

    # ---- What the fonts can show.

    def missing_signs(self, text):
        """The characters of a text, as it is and in capitals, that one of the interface's two faces does not have."""
        if self.drawn is None:
            self.drawn = [fonts.characters(self.root / face) for face in FACES]
        return sorted({c for c in unicodedata.normalize("NFC", text) + text.upper() if c != "\n" and any(ord(c) not in face for face in self.drawn)})

    def text(self, where, text):
        """What holds for every text a language shows."""
        if not isinstance(text, str) or len(text.encode("utf-8", "replace")) > LONGEST_TEXT:
            return self.error(where, "is no text, or too long")
        if UNCLEAN.search(text):
            return self.error(where, "has a control character or one that turns the direction of the writing")
        if signs := self.missing_signs(text):
            self.error(where, "has signs the game's fonts do not have: " + " ".join(f"{c} (U+{ord(c):04X})" for c in signs))

    # ---- A language's own file.

    def language(self, code):
        """language.json as {plurals, name, ...}; None when it cannot be used."""
        path, where = self.home / code / LANGUAGE, f"content/locales/{code}/{LANGUAGE}"
        before = len(self.errors)
        try:
            data = load(path)
        except (OSError, ValueError) as e:
            self.error(where, e)
            return None
        for key in data.keys() - KNOWN:
            print(f'{where}: "{key}" is not known and has no effect')
        if data.get("format") != 1:
            self.error(where, 'needs "format": 1')
        if not isinstance(data.get("name"), str) or not data["name"] or len(data["name"].encode()) > 40:
            self.error(where, 'needs "name", the language\'s name in itself')
        else:
            self.text(f"{where}: name", data["name"])
        if not isinstance(data.get("complete", False), bool):
            self.error(where, '"complete" is true or false')
        tags = data.get("for", [])
        if not isinstance(tags, list) or not all(isinstance(t, str) and CODE.fullmatch(t) for t in tags):
            self.error(where, '"for" is a list of language codes')
            tags = []
        rules = {}
        plurals = data.get("plurals", {})
        for form, rule in plurals.items() if isinstance(plurals, dict) else [("", None)]:
            rules[form] = plural.read(rule)
            if form not in plural.FORMS or rules[form] is None:
                self.error(where, f'the rule of "{form}" in "plurals" cannot be read')
        numbers = data.get("numbers", {})
        if not isinstance(numbers, dict):
            self.error(where, '"numbers" is no object')
            numbers = {}
        for sign in ("decimal", "group", "minus"):
            if sign in numbers:
                if not isinstance(numbers[sign], str) or not 1 <= len(numbers[sign].encode()) <= 4:
                    self.error(where, f'"{sign}" is one sign')
                else:
                    self.text(f"{where}: {sign}", numbers[sign])
        grouped = numbers.get("groupFrom", 1000)
        if isinstance(grouped, bool) or not isinstance(grouped, (int, float)) or not 1000 <= grouped <= 1e9:
            self.error(where, '"groupFrom" is a number from 1000 on')
        capitals = data.get("capitals", {})
        for small, large in capitals.items() if isinstance(capitals, dict) else [("", None)]:
            if not isinstance(large, str) or not 1 <= len(small.encode()) <= 4 or not 1 <= len(large.encode()) <= 4:
                self.error(where, '"capitals" holds pairs of single letters')
            else:
                self.text(f"{where}: capitals", small + large)
        if len(self.errors) > before:
            return None
        return {"rules": rules, "tags": [t.lower() for t in tags] + [code.lower()], "complete": data.get("complete", False), "named": data["name"] != code, "signs": bool(numbers)}

    def left_out(self, code, language):
        """What --new cannot know and somebody has to write. The files can be read without it, so nothing else would say so."""
        where = f"content/locales/{code}/{LANGUAGE}"
        if not language["named"]:
            self.error(where, f'"name" is still the code: write the language\'s name in itself, as the menu shows it')
        if common_language(code):
            return
        if not language["rules"]:
            print(f'{where}: "plurals" is empty. Is it true that the language has one form for every number? If not, write its rules, then run --update {code}')
        if not language["signs"]:
            print(f'{where}: "numbers" is empty. Is it true that the language writes 1,234.5 as English does?')

    # ---- A language's texts.

    def pattern(self, where, key, text, use, optional=()):
        """Whether the places of a text are those of its English."""
        english = key.split("|")[0]
        wanted, has = set(PLACE.findall(english)), set(PLACE.findall(text))
        if wrong := sorted(has - wanted):
            self.error(where, "has places the English does not have: " + " ".join("{%s}" % w for w in wrong))
        if lost := sorted(wanted - has - set(optional)):
            self.error(where, "lacks " + " ".join("{%s}" % w for w in lost))
        # {key} is drawn as a key cap, which stands apart from the words.
        if re.search(r"\S\{key\}|\{key\}\S", text):
            self.error(where, "needs a space before and behind {key}")
        self.text(where, text)

    def entry(self, where, key, value, rules):
        """Checks one entry; whether it has a text."""
        use = self.wanted.get(key)
        if isinstance(value, str):
            if value and use and use.count and plural.forms(rules) != [plural.OTHER]:
                self.error(where, "needs one text for each form: " + ", ".join(plural.forms(rules)))
            if value:
                self.pattern(where, key, value, use)
            return bool(value)
        if not isinstance(value, dict):
            self.error(where, "is neither a text nor an object of plural forms")
            return False
        if use and not use.count:
            self.error(where, "is a text without a number: it has no plural forms")
        if unknown := sorted(set(value) - set(plural.forms(rules))):
            self.error(where, "has forms the language does not have: " + ", ".join(unknown))
            return False
        if not any(value.values()):
            return False
        if lost := [f for f in plural.forms(rules) if not value.get(f)]:
            self.error(where, "lacks the form " + ", ".join(f"{f} ({', '.join(plural.example(rules, f))})" for f in lost))
        for form, text in value.items():
            if text:
                self.pattern(f"{where}, {form}", key, text, use, ("n",) if plural.single(rules, form) else ())
        return True

    def tables(self, code, rules):
        """The language's keys: {key: whether it has a text}."""
        out, places = {}, {}
        for path in sorted((self.home / code).iterdir()):
            where = f"content/locales/{code}/{path.name}"
            if path.name == LANGUAGE:
                continue
            if not path.is_file() or not TABLE.fullmatch(path.name):
                self.error(where, "is no file of texts (small letters, digits and -, ending in .json)")
                continue
            try:
                data = load(path)
            except (OSError, ValueError) as e:
                self.error(where, e)
                continue
            for key, value in data.items():
                if key in out:
                    self.error(where, f'"{shorten(key)}" stands in {places[key]} already')
                places[key] = path.name
                out[key] = self.entry(f'{where}: "{shorten(key)}"', key, value, rules)
        if len(out) > MOST_ENTRIES:
            self.error(f"content/locales/{code}", f"has more than {MOST_ENTRIES} texts")
        return out

    def codes(self):
        out = []
        for path in sorted(self.home.iterdir()) if self.home.is_dir() else []:
            if path.is_dir():
                if CODE.fullmatch(path.name) and path.name != "en":
                    out.append(path.name)
                else:
                    self.error(f"content/locales/{path.name}", "is no language code such as fr or pt-BR" if path.name != "en" else "English is the sources' own language")
        if len(out) > MOST_LANGUAGES:
            self.error("content/locales", f"has more than {MOST_LANGUAGES} languages")
        return out

    def missing(self, texts):
        """The texts of the sources a language lacks, each once."""
        out = {}
        for use in self.uses:
            if not any(texts.get(key) for key in use.keys):
                out.setdefault(use.keys[0], use)
        return out

    def run(self, complete=(), listed=()):
        taken = {}
        for code in self.codes():
            language = self.language(code)
            if language is None:
                continue
            self.left_out(code, language)
            if language["complete"] and not EVERY_SCREEN:
                self.error(f"content/locales/{code}/{LANGUAGE}", '"complete" must stay false until every screen of the game can be translated')
            for tag in language["tags"]:
                if tag in taken:
                    self.error(f"content/locales/{code}/{LANGUAGE}", f"{tag} belongs to {taken[tag]} already")
                taken[tag] = code
            texts = self.tables(code, language["rules"])
            missing = self.missing(texts)
            old = [key for key in texts if key not in self.wanted]
            now = {key: None for key in missing}
            outdated = {}
            for key in old:
                if near := difflib.get_close_matches(key, now, 1, 0.6):
                    outdated[key] = near[0]
            unused = [key for key in old if key not in outdated]
            total = len({use.keys[0] for use in self.uses})
            finished = "" if language["complete"] else ", not finished: only a player's choice shows it"
            print(f"{code}: {total - len(missing)} of {total} texts, {len(missing)} missing, {len(outdated)} outdated, {len(unused)} unused{finished}")
            if language["complete"] and missing:
                print(f"{code}: is called complete and lacks {len(missing)} texts: everybody whose computer speaks it sees those in English")
            if code in listed:
                for key, use in missing.items():
                    print(f'  missing   {use.area}.json "{key}"  ({use.where})')
                for key, near in outdated.items():
                    print(f'  outdated  "{key}"\n     is now  "{near}"')
                for key in unused:
                    print(f'  unused    "{key}"')
            if code in complete:
                for key, use in missing.items():
                    self.error(f"content/locales/{code}", f'"{shorten(key)}" has no text ({use.where})')
        for code in complete:
            if code not in self.codes():
                self.error(f"content/locales/{code}", "there is no such language")
        return self.errors

    # ---- Files for translators.

    def empty(self, texts, files, rules):
        """What has to be filled in as {file: {key: entry}}: the missing texts, empty, and the counts that lack a form."""
        out, forms = {}, plural.forms(rules)
        for key, use in self.missing(texts).items():
            if key not in texts:
                out.setdefault(f"{use.area}.json", {})[key] = {f: "" for f in forms} if use.count else ""
        # The rules may have been written or changed after the entry was made. What is filled in stays.
        for name, entries in files.items():
            for key, value in entries.items():
                use = self.wanted.get(key)
                if use and use.count and (value == "" or isinstance(value, dict)):
                    has = value or {}
                    whole = {f: has.get(f, "") for f in forms} | {f: text for f, text in has.items() if text}
                    if whole != value:
                        out.setdefault(name, {})[key] = whole
        return out

    def new(self, code):
        if not CODE.fullmatch(code) or code == "en" or (self.home / code).exists():
            sys.exit(f"{code}: no language code such as fr or pt-BR, or the language is there already")
        if cannot_be_written(code):
            print(f"WARNING: the game cannot show {code} yet. Its fonts lack the letters of this language: every text in them fails the check and is not\n"
                  "accepted, until somebody adds a font to the game (content/locales/README.md, \"What works today\"). Ask before you translate.")
        data = {"format": 1, "name": code, "for": [], "complete": False, "plurals": {}, "numbers": {}, "capitals": {}}
        data.update(common_language(code) or {})
        folder = self.home / code
        folder.mkdir(parents=True)
        write(folder / LANGUAGE, data)
        self.fill(code)
        if data["name"] == code:
            print(f"{code} is not in tools/words-check/languages.json: write its name, plural rules and signs into {folder / LANGUAGE}, then run --update {code}")

    def fill(self, code):
        language = self.language(code)
        if language is None:
            sys.exit("\n".join(self.errors))
        texts, files = self.tables(code, language["rules"]), {}
        for path in sorted((self.home / code).iterdir()):
            if path.name != LANGUAGE and TABLE.fullmatch(path.name):
                try:
                    files[path.name] = load(path)
                except (OSError, ValueError) as e:
                    sys.exit(f"{path.relative_to(self.root)}: {e}")
        for name, entries in sorted(self.empty(texts, files, language["rules"]).items()):
            path = self.home / code / name
            write(path, {**files.get(name, {}), **entries})
            print(f"{path.relative_to(self.root)}: {len(entries)} texts to fill in")


def write(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--root", default=ROOT, help=argparse.SUPPRESS)  # another tree: the tests
    parser.add_argument("--list", nargs="?", const="*", metavar="code")
    parser.add_argument("--complete", action="append", default=[], metavar="code")
    parser.add_argument("--new", metavar="code")
    parser.add_argument("--update", metavar="code")
    args = parser.parse_args()
    checker = Checker(args.root)
    if args.new or args.update:
        checker.new(args.new) if args.new else checker.fill(args.update)
        return 0
    errors = checker.run(args.complete, checker.codes() if args.list == "*" else [args.list] if args.list else [])
    print("\n".join(errors) if errors else "words-check: no errors")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
