# The game in other languages

Every folder here is one language: `de/` is German. The game finds the folders by itself and lists each
language in the main menu's settings under its own name. A new language needs no line of code.

English is the language the game is written in. It has no folder: the English texts stand in the
sources, and whatever a language does not have yet is shown in English.

## What works today

Languages written from left to right in Latin, Cyrillic or Greek letters. Japanese, Chinese, Korean, Thai, Arabic,
Hebrew, Persian, Urdu, the Indian scripts, Georgian, Armenian and Ethiopic do **not** work yet: they need another font
and, for some, another direction of the writing, and that is work on the program, not on a folder. The check fails on
every sign the game's fonts do not have. The file name `font.ttf` in a language's folder is reserved for later; nothing
reads it today.

Only the main menu's Settings panel goes through this system yet. The other screens are still English in every
language and follow one by one; `--update` brings their texts into the files.

## Add a language

You need Python 3 and the repository, no build tools. On Windows the command is usually `py` instead of `python3`.

1. Make the folder. The code is that of the language (`fr`), with the region where it matters (`pt-BR`).

   ```sh
   python3 tools/words-check/check.py --new fr
   ```

2. Look over `language.json` (see below). For about twenty languages the tool fills it in. For any other, write the
   name, the plural rules and the number signs yourself and then run `check.py --update fr`, which adds the plural
   forms to the texts.
3. Write your texts between the empty quotation marks behind the English ones. Save the files as UTF-8.
4. Check them. Errors are named with file and text; `--list` also names what is still missing.

   ```sh
   python3 tools/words-check/check.py --list fr
   ```

5. Look at them in the game. A downloaded package will do: copy your folder to the other languages there,
   and start the game again, because it reads the files at its start. From the package's own folder that is

   | | Folder | Start in your language |
   |---|---|---|
   | Linux | `Game/Cyberlane/Content/Data/content/locales/` | `./cyberlane -CyberlaneLanguage=fr` |
   | Windows | `Cyberlane\Content\Data\content\locales\` | `.\Cyberlane.exe -CyberlaneLanguage=fr` |

   Without the option, choose it in the main menu: Settings, Language. A package without a folder `locales`
   is older than this system.

You need not finish before you offer your work. Leave `"complete": false` as it is, also when no text is
missing any more: see `complete` below.

## The texts

The files with texts (`menu.json`, `session.json`, ...) are named after the parts of the game. The English text is
on the left and stays as it is, yours is on the right:

```json
"Camera pan speed": "Kameratempo"
```

- **Places in braces** are filled by the game: `"Join {server}"`. Keep each of them, spelled the same, in
  whatever order your sentence needs. `{key}` is drawn as a key and has a space on both sides.
- **A word after `|`** says where the text stands, because English uses one word for two things:
  `"Credits|acknowledgements"` are the people who made the game, not the money. You may add such an entry
  or leave it to the plain one.
- **Numbers of things** have one text for each form your language has:

  ```json
  "{n} entries": {"one": "{n} Eintrag", "other": "{n} Einträge"}
  ```

  Which forms there are follows from `plurals` in `language.json`. A form for one single number may leave
  `{n}` out ("one entry").
- An empty text is one that is still to come. It is shown in English.
- Names of players, servers, Programs and Operatives are not in here. They are the same for everybody.
- `Program`, `Operative`, `Node`, `Gate`, `Core`, `Lane` and `Credits` are words of the game's world: signs and
  voices say them too. Decide once for your language whether you keep them, and then stay with it.
- Write as you speak to a friend, briefly: most texts stand on buttons and in narrow rows. Capitals are
  made by the game where the design wants them.

## language.json

```json
{
  "format": 1,
  "name": "Português (Brasil)",
  "for": ["pt"],
  "complete": false,
  "plurals": {"one": "i = 0..1"},
  "numbers": {"decimal": ",", "group": ".", "groupFrom": 1000, "minus": "-"},
  "capitals": {}
}
```

- `name`: the language's name in the language itself, as the menu shows it.
- `for`: other codes this language is also for. Without it, `pt-BR` is for Brazil alone. A code alone (`pt`)
  is for all of its regions that have no folder of their own.
- `complete`: while it is `false`, the language is shown to nobody who did not choose it. With `true`, everybody whose
  computer speaks it gets it at the first start. **It stays `false` for every language until all screens of the game
  go through this system**; the check refuses `true` before that, because those players would get a few translated
  rows in an English game. After that, `check.py --complete fr` must pass before you set it.
- `plurals`: a rule for each form besides `other`, as in the
  [Unicode project's table](https://www.unicode.org/cldr/charts/latest/supplemental/language_plural_rules.html);
  the notation is described in `native/client/words/plural.h`. Leave out what is there after `@`. A language
  without forms (Indonesian) has `{}`. After a change here run `--update fr`: it adds the new forms to your texts.
- `numbers`: the sign before the decimals, the one between groups of three, and from which number on groups
  are made (Polish writes 1234 but 12 345: `10000`). Take U+00A0 for a space: the narrow one (U+202F) is missing
  in one of the game's fonts.
- `capitals`: pairs for what the general rule gets wrong, `{"i": "İ"}` in Turkish.

## When the English changes

The entry of a changed text no longer fits and the game shows the new English. The check calls it outdated and
names the new text; `--update fr` adds what is new with empty texts. Move your words over and delete the old
entry. None of this fails the check: a change of the English must not wait for ten translators.
