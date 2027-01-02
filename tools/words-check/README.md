# words-check

`check.py` holds the languages in [content/locales](../../content/locales/README.md) against the English texts of the
sources. It needs Python 3 and nothing else.

| Command | Does |
|---|---|
| `check.py` | checks every language; one line each with what is missing, outdated and unused |
| `check.py --list [code]` | the same, naming every such text and the source line of the English |
| `check.py --complete <code>` | a missing text of this language is an error too, for a language that is called finished |
| `check.py --new <code>` | makes the folder of a new language with every text, ready to be filled in |
| `check.py --update <code>` | adds the texts a language lacks to its files, empty |

It fails (exit code 1) on what the game could not show: broken JSON, a key that stands twice, places in braces
that differ from the English, plural forms the language's rule asks for and the text lacks, signs that are missing
in the game's two typefaces, two languages for one code, a language whose name is still its code. A gap is no error,
because the game shows English there. A question about empty `plurals` or `numbers` is no error either; a language in
`languages.json` is not asked.

`EVERY_SCREEN` in `check.py` says whether the whole game goes through the lookup. While it is `False`, `"complete": true` is
an error for every language.

`collect.py` finds the English in the sources: the literals in the calls `say`, `sayIn`, `sayFormat`, `sayCount` and
`WORDS` of `native/client/words/say.h` and their namesakes in `CyberlaneWords.h`. The folder of the source names the file
its texts go to. A call with a literal inside a longer expression (`say(on ? "On" : "Off")`) is an error: nobody would see
its texts. `plural.py` reads plural rules; `native/client/words/plural.cpp` does the same in the game and both are
tested with `native/tests/client/fixtures/plurals.json`. `languages.json` holds what `--new` knows about languages.

```sh
python3 tools/words-check/test_check.py
```
