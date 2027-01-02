#!/usr/bin/env python3
"""Tests of words-check: the plural rules shared with the game, the collecting of the English and the check itself, in a
throw-away tree with languages the game does not ship. Run: python3 tools/words-check/test_check.py"""
import contextlib, io, json, pathlib, sys, tempfile, unittest, unittest.mock

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import check, collect, fonts, plural

SOURCES = {
    "native/client/session/a.cpp": '''#include "client/words/say.h"
// say("in a comment")
std::string f() { return say("System") + sayIn("sound", "Off") + sayFormat("Join {server}", {{"server", name}}); }
std::string g(double n) { return sayCount(n, 0, "{n} seat", "{n} seats"); }
static const char* TABLE[] = {WORDS("Two " "parts \\u2026")};
std::string h() { return say(TABLE[0]) + this->say("a member's"); }
''',
    "native/client/session/b.cpp": 'void f() { say("another say"); }',
    "native/client/shop/c.test.cpp": '#include "client/words/say.h"\nsay("no test here");' ,
    "unreal/Cyberlane/Source/CyberlaneUI/Private/Menu/D.cpp": 'using CyberlaneWords::Say;\nauto X = Say("Press {key} to go");',
}
ALL = {"menu.json": {"Press {key} to go": "{key} p"},
       "session.json": {"System": "S", "Off|sound": "o", "Join {server}": "{server} j", "{n} seats": {"one": "a", "few": "{n} b", "many": "{n} c", "other": "{n} d"},
                        "Two parts …": "t"}}
POLISH = {"format": 1, "name": "Polski", "plurals": {
    "one": "i = 1 and v = 0", "few": "v = 0 and i % 10 = 2..4 and i % 100 != 12..14",
    "many": "v = 0 and i != 1 and i % 10 = 0..1 or v = 0 and i % 10 = 5..9 or v = 0 and i % 100 = 12..14"}}


class Tree(unittest.TestCase):
    def setUp(self):
        held = tempfile.TemporaryDirectory(prefix="words-check-")
        self.addCleanup(held.cleanup)
        self.root = pathlib.Path(held.name)
        for name, text in SOURCES.items():
            self.put(name, text)
        for face in check.FACES:
            (self.root / face).parent.mkdir(parents=True, exist_ok=True)
            (self.root / face).symlink_to(check.ROOT / face)

    def put(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text if isinstance(text, str) else json.dumps(text), encoding="utf-8")

    def polish(self, tables=ALL, **language):
        self.put("content/locales/pl/language.json", {**POLISH, **language})
        for name, table in tables.items():
            self.put(f"content/locales/pl/{name}", table)

    def run_check(self, **options):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            errors = check.Checker(self.root).run(**options)
        return errors, out.getvalue()

    def one_error(self, part, **options):
        errors, _ = self.run_check(**options)
        self.assertEqual(len(errors), 1, errors)
        self.assertIn(part, errors[0])


class Plurals(unittest.TestCase):
    def test_the_same_answers_as_the_game(self):
        shared = json.loads((check.ROOT / "native/tests/client/fixtures/plurals.json").read_text(encoding="utf-8"))
        for name, language in shared["languages"].items():
            rules = {form: plural.read(rule) for form, rule in language["rules"].items()}
            self.assertNotIn(None, rules.values(), name)
            for form, *numbers in language["samples"]:
                for shown in numbers:
                    self.assertEqual(plural.form(rules, shown), form, f"{name} {shown}")
            self.assertEqual([f for f in plural.forms(rules) if plural.single(rules, f)], language["single"], name)
        for text in shared["unreadable"]:
            self.assertIsNone(plural.read(text), text)

    def test_every_known_language_can_be_read(self):
        known = json.loads((HERE / "languages.json").read_text(encoding="utf-8"))["languages"]
        for code, language in known.items():
            self.assertTrue(check.CODE.fullmatch(code), code)
            for form, rule in language["plurals"].items():
                self.assertIn(form, plural.FORMS)
                self.assertIsNotNone(plural.read(rule), f"{code} {form}")


class Collecting(Tree):
    def test_every_call_with_its_file_and_nothing_else(self):
        found, errors = collect.uses(self.root)
        self.assertEqual(errors, [])
        self.assertEqual([(u.keys, u.count, u.area) for u in found], [
            (["System"], False, "session"), (["Off|sound", "Off"], False, "session"), (["Join {server}"], False, "session"),
            (["{n} seats"], True, "session"), (["Two parts …"], False, "session"), (["Press {key} to go"], False, "menu")])
        self.assertEqual(found[0].where, "native/client/session/a.cpp:3")

    def test_a_count_needs_its_literals(self):
        self.put("native/client/session/z.cpp", '#include "client/words/say.h"\nvoid f() { sayCount(n, 0, one, other); }')
        self.one_error("needs its English as a literal")

    def test_a_choice_inside_the_call_is_an_error_and_an_entry_is_none(self):
        for call in ('say(on ? "Sound is on" : "Sound is off")', 'sayFormat(late ? "Join {a} late" : "Join {a}", {{"a", name}})', 'say("Join " + name)',
                     'say(std::string(on ? "On" : "Off"))', 'sayIn("sound", on ? "On" : "Off")', 'sayCount(n, 0, on ? "{n} a" : "{n} b", "{n} c")'):
            with self.subTest(call=call):
                self.put("native/client/session/z.cpp", f'#include "client/words/say.h"\nvoid f() {{ {call}; }}')
                _, errors = collect.uses(self.root)
                self.assertEqual(len(errors), 1, errors)
                self.assertIn("z.cpp:2: say", errors[0])
        self.put("native/client/session/z.cpp", '#include "client/words/say.h"\nauto f() { return say(at(1, 2)) + say(TABLE[k], "x") + (on ? say("System") : say("Two " "more")); }')
        found, errors = collect.uses(self.root)
        self.assertEqual(errors, [])
        self.assertEqual([u.key for u in found if u.where.startswith("native/client/session/z")], ["System", "Two more"])


class Checking(Tree):
    def test_a_whole_language(self):
        self.polish()
        errors, out = self.run_check(complete=["pl"])
        self.assertEqual(errors, [])
        self.assertIn("pl: 6 of 6 texts, 0 missing, 0 outdated, 0 unused, not finished", out)

    def test_gaps_are_no_errors_unless_asked(self):
        self.polish({"session.json": {"System": "", "Off": "o", "Join server": "x", "Gone for good": "y"}}, complete=True)
        self.one_error("must stay false until every screen")
        everything = unittest.mock.patch.object(check, "EVERY_SCREEN", True)
        everything.start()
        self.addCleanup(everything.stop)
        errors, out = self.run_check(listed=["pl"])
        self.assertEqual(errors, [])
        self.assertIn("pl: 1 of 6 texts, 5 missing, 1 outdated, 1 unused\n", out)
        self.assertIn("pl: is called complete and lacks 5 texts", out)
        self.assertIn('outdated  "Join server"\n     is now  "Join {server}"', out)
        self.assertIn('unused    "Gone for good"', out)
        errors, _ = self.run_check(complete=["pl"])
        self.assertEqual(len(errors), 5)

    def test_errors(self):
        def with_text(key, value):
            table = {**ALL["session.json"], key: value}
            self.polish({**ALL, "session.json": table})
        for key, value, part in [
                ("Join {server}", "j {sever}", "{sever}"),
                ("Join {server}", "j", "lacks {server}"),
                ("System", "a\u202eb", "turns the direction"),
                ("System", "日", "U+65E5"),
                ("System", {"other": "S"}, "without a number"),
                ("System", 3, "neither a text"),
                ("{n} seats", "{n} s", "one text for each form"),
                ("{n} seats", {"one": "a", "few": "{n}", "other": "{n}"}, "lacks the form many (0, 5"),
                ("{n} seats", {"one": "a", "two": "{n}", "few": "{n}", "many": "{n}", "other": "{n}"}, "does not have: two"),
                ("{n} seats", {"one": "a", "few": "b", "many": "{n}", "other": "{n}"}, "lacks {n}")]:
            with self.subTest(key=key, value=value):
                with_text(key, value)
                errors, _ = self.run_check()
                self.assertTrue(errors and part in errors[0], errors)
        self.polish({**ALL, "menu.json": {"Press {key} to go": "p{key}"}})
        self.one_error("space before and behind {key}")

    def test_files_that_cannot_be_read(self):
        self.polish()
        self.put("content/locales/pl/session.json", '{"System": "a", "System": "b"}')
        self.one_error('"System" stands twice')
        self.put("content/locales/pl/session.json", '{"System": ')
        self.one_error("session.json")
        self.put("content/locales/pl/session.json", {"Press {key} to go": "{key}"})
        self.one_error("stands in menu.json already")
        self.put("content/locales/pl/session.json", {})
        self.put("content/locales/pl/Notes.txt", "")
        self.one_error("is no file of texts")

    def test_language_files(self):
        for change, part in [({"format": 2}, "format"), ({"name": ""}, "name"), ({"name": "日本語"}, "fonts"), ({"plurals": {"one": "n is 1"}}, "cannot be read"),
                             ({"numbers": {"group": "\u202f"}}, "U+202F"), ({"numbers": {"groupFrom": 3}}, "groupFrom"), ({"for": ["Polish"]}, "codes"),
                             ({"capitals": {"i": ""}}, "capitals"), ({"complete": "no"}, "complete")]:
            with self.subTest(change=change):
                self.polish(**change)
                self.one_error(part)
        self.polish()
        self.put("content/locales/cs/language.json", {"format": 1, "name": "x", "for": ["pl"]})
        self.one_error("pl belongs to cs already")
        self.put("content/locales/cs/language.json", {"format": 1, "name": "x"})
        self.put("content/locales/Czech/language.json", {})
        self.one_error("is no language code")

    def test_a_new_language_is_made_and_kept_up(self):
        with contextlib.redirect_stdout(io.StringIO()):
            check.Checker(self.root).new("ru")
        home = self.root / "content/locales/ru"
        self.assertEqual(json.loads((home / "language.json").read_text(encoding="utf-8"))["name"], "Русский")
        session = json.loads((home / "session.json").read_text(encoding="utf-8"))
        self.assertEqual(session["{n} seats"], {"one": "", "few": "", "many": "", "other": ""})
        self.assertEqual(session["Off|sound"], "")
        errors, out = self.run_check()
        self.assertEqual(errors, [])
        self.assertIn("ru: 0 of 6 texts, 6 missing", out)
        session["System"] = "Система"
        self.put("content/locales/ru/session.json", session)
        self.put("native/client/menu/e.cpp", '#include "client/words/say.h"\nsay("New here");')
        with contextlib.redirect_stdout(io.StringIO()):
            check.Checker(self.root).fill("ru")
        self.assertEqual(json.loads((home / "session.json").read_text(encoding="utf-8"))["System"], "Система")
        self.assertIn("New here", json.loads((home / "menu.json").read_text(encoding="utf-8")))
        for code in ("ru", "en", "../x", "Russian"):
            with self.assertRaises(SystemExit):
                check.Checker(self.root).new(code)

    def test_a_language_the_tool_does_not_know(self):
        def tool(does, *arguments):
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                getattr(check.Checker(self.root), does)(*arguments)
            return out.getvalue()
        self.assertNotIn("WARNING", tool("new", "lt"))
        home = self.root / "content/locales/lt"
        session = json.loads((home / "session.json").read_text(encoding="utf-8"))
        self.assertEqual(session["{n} seats"], {"other": ""})
        self.one_error('"name" is still the code')
        language = json.loads((home / "language.json").read_text(encoding="utf-8"))
        self.put("content/locales/lt/language.json", {**language, "name": "Lietuvių"})
        errors, out = self.run_check()
        self.assertEqual(errors, [])
        self.assertIn('"plurals" is empty', out)
        self.assertIn('"numbers" is empty', out)
        # The rules come after the files: --update adds their forms and keeps what is written.
        self.put("content/locales/lt/session.json", {**session, "{n} seats": {"other": "{n} vietų"}, "System": "Sistema"})
        self.put("content/locales/lt/language.json", {**language, "name": "Lietuvių", "numbers": {"decimal": ","}, "plurals": {
            "one": "n % 10 = 1 and n % 100 != 11..19", "few": "n % 10 = 2..9 and n % 100 != 11..19", "many": "f != 0"}})
        self.assertIn("session.json: 1 texts to fill in", tool("fill", "lt"))
        session = json.loads((home / "session.json").read_text(encoding="utf-8"))
        self.assertEqual(session["{n} seats"], {"one": "", "few": "", "many": "", "other": "{n} vietų"})
        self.assertEqual(session["System"], "Sistema")
        self.assertEqual(tool("fill", "lt"), "")
        self.assertNotIn("is empty", self.run_check()[1])

    def test_a_language_the_fonts_cannot_write(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            check.Checker(self.root).new("ja")
        self.assertIn("WARNING: the game cannot show ja yet", out.getvalue())
        for code, answer in [("zh-Hant-TW", True), ("ar-EG", True), ("sr-Arab", True), ("pa-Latn", False), ("sr-Latn", False), ("pt-BR", False), ("es-419", False)]:
            self.assertEqual(check.cannot_be_written(code), answer, code)


class Fonts(unittest.TestCase):
    def test_the_shipped_faces(self):
        for face in check.FACES:
            drawn = fonts.characters(check.ROOT / face)
            for sign in "AzßẞÄğİжΩ–…\u00a0":
                self.assertIn(ord(sign), drawn, face)
            self.assertNotIn(ord("日"), drawn)


if __name__ == "__main__":
    unittest.main()
