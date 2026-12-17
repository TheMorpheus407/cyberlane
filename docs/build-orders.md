# Build orders and auto-buy

Build orders combine saved Program presets with auto-buy. A build order is a shopping list in order, made in the
menu before a match; in the match the game buys from it by itself.

## For the player

- **Menu, tile "Build orders".** "New build order" opens the editor: the match shop's own sheet with endless
  Credits. Buy as in a match (a stat, a Program on a key, an upgrade of that Program, …); every purchase is added
  to the purchase order on the left with its price and the running total. The minus of a row takes the last such
  purchase out of the order again; removing a Program takes out its purchase and everything bought for it; the ×
  of an entry removes that entry (entries that depended on it go with it); "Undo last" removes the last one.
  A build order has a name and is for any Operative or for one. Saved build orders can be edited, duplicated and
  deleted.
- **Which one is used.** "Auto-buy for <Operative>" in the tile sets the build order in force for the Operative
  picked in the menu or the room ("Off: buy by hand" is the default). The choice is kept per Operative. The first
  build order a player saves is put to use for the picked Operative at once.
  In the Unreal game the tile is always for the Operative the player plays next: the one picked last in a room
  (kept like the browser's `cyberlane.figure.v1`), else the one the room gives the own seat, else LUX, which a
  quick match gives a player who never picked. Its home screen has no
  Operative to pick, so before this the tile offered no choice and no build order was ever in force. Build orders
  saved then are put in force once, the first that fits, as the rule above would have done at their save; a choice
  made since, "Off" included, is kept (`cyberlane.presets.adopted.v1` marks that this was done).
- **In the match.** Whenever the shop is in reach (in the own base, or while offline) and the wallet pays for the
  next entries, they are bought at once, together and in order, without a click. The first purchase comes when the
  match's clock starts (the game waits for it: a commit during the loading is refused, and its retries would buy
  seconds later, when the player may have left the base). A notice names what was bought
  ("Auto-buy: Weapon power ×2, Needle · 1057 CR"). The shop's top bar shows the progress and pauses or resumes
  auto-buy ("Auto-buy 3/12 · pause"). Buying by hand works at any time: a purchase that is exactly the next entry
  (or the next few) moves the order on; any other purchase leaves it where it was. An entry the shop no longer
  offers for the build at hand (a Program slot limit, a step of a Program that was sold) is skipped and said.
- **Everything the shop sells is an entry.**
  A build order holds any step of the shop: every stat and level, every Program and Daemon, every value's level,
  every scaling of a value (open the Program with a click on its row, then "+ scaling" under the value), added
  effects, recharge sources, conditions, and the switches of shape, mode and hit rule. A switch that makes the
  Program cheaper is an entry that pays Credits back ("104 CR back"), and so is a level taken off a starter or
  one of its effects removed. A minus or a removal of something this order bought takes that entry out instead.
  Not expressible: Programs written in the match shop's advanced editor, which are no shop steps.
- **A Program is bought once unless the order says otherwise** (an upgrade must never buy the Program a second
  time). Every Program purchase in an order names the copy it buys. Clicking a starter the order already holds records a further copy, said in plain words ("Needle (a second
  copy)", and in the starter chooser of the shop and the editor). Build orders saved before 2026-11-24 are migrated
  when they are loaded: a repeated purchase of the same Program waits, marked in the list, until the player keeps
  it as a second copy ("Keep as a second copy") or removes it; it is never bought meanwhile. Entries that no longer
  fit stay in the list with the reason; the tile and the start of a match say so, and nothing else is bought in
  their place.
- **Passing build orders on** (a build order can be exported to a file and imported from one). In the tile every
  build order has "Export" (a small file, `<name>.build-order.json`) and "Copy" (the same text to the
  clipboard); the editor has "Export file" and "Copy as text" for the order being edited. To import: "Import
  file", "Paste", Ctrl+V on the tile, or drop a file onto the tile or onto the open editor. An import is always
  a new build order with a name of its own (a second "Smoke carry" becomes "Smoke carry 2"); it never replaces
  one, and it can be renamed in the editor. Entries this game's shop does not know are left out and named in the
  message; a text that is no build order, or one from a newer version of the game, is refused with the reason.
- **Where they are stored.** In the browser for guests; with the account for signed-in players (the account's
  copy counts; build orders made as a guest in the same browser are added to it at the first sign-in). They are
  part of the account export and are deleted with the account.

Prices in the editor are reference prices (shipped balance, the human command window, team size 4). A match
charges its own prices; the order itself carries none.

## How it works

- A preset is `{ id, name, figure | null, steps }` with `steps` being catalogue step ids
  (`docs/shop-catalogue.md`, "Stable Step ID Grammar"), except that a Program purchase names its instance:
  `add:<entry>:<instance>` (`add:needle:needle`, a second copy `add:needle:needle-2`). Upgrades name theirs already
  (`prog:needle:…`). Shape and limits: `packages/protocol/src/presets.ts` (40 presets, 300 steps each), checked by
  the same function in the client and on the server. The library carries its format (`version`, now 2; none is
  format 1, the first build, where `add:<entry>` bought one more copy whenever it was replayed).
  `packages/client/src/presets/entries.ts` resolves entries, migrates format 1 (without the shop: the first
  purchase of each Program names its instance, a repeat keeps the old form and waits) and checks an order. Shared
  files are format 2 as well; a format-1 file is migrated on import.
- Account storage: `GET /api/account/presets`, `POST /api/account/presets {library}` (`packages/server/src/api.ts`),
  one JSON row per account (`preset_library`, migration 4 of `packages/accounts/src/db.ts`).
- Auto-buy is the client's (`packages/client/src/presets/autoBuy.ts`, the plan in `autoBuyPlan.ts`): it takes the
  longest run of next entries the wallet pays for, applies them to the current build with the core's `findStep`,
  and sends one `commit` of the resulting build, bound to the build revision and the cost it computed. The server
  prices and checks it like any purchase. A commit that arrives after the build changed is refused as stale and
  never overwrites a purchase made by hand; a different server price (a reservation in force) is taken once if the
  wallet pays it; any other refusal is retried after 1.5 s, doubling up to 12 s.
- No message of the match protocol changed and its version stayed as it was. Bots and scripts are untouched. A
  script package that shops on the same seat works alongside: its purchases count like purchases by hand.

- An entry is any catalogue step (`autoBuyPlan.ts`, `orderModel.ts`): nothing filters by kind or by direction, so
  kinds the catalogue gains (what a Wall stops, once that lands) are entries without a change. A plan adds up
  `cost - refund` of its entries and commits bound to `{revision, cost}` or, when the entries together make the
  build cheaper, `{revision, cost: 0, refund}`.
- The shared file (`packages/client/src/presets/share.ts`, read strictly, never used as markup):

  ```json
  {
    "format": "cyberlane-build-order",
    "version": 1,
    "name": "Smoke carry",
    "figure": null,
    "entries": ["stat:weapon:up", "stat:fireRate:up", "add:sweep"]
  }
  ```

  `figure` is the Operative's id or null for any. Refused: no JSON, no `format` mark, a `version` above 1, more
  than 300 entries, an entry that has not the shape of a step id, a text over 96 KB, an order of which no entry
  exists in the shop. Mended with a note: a missing name, an unknown Operative (the order then fits any),
  entries the shop does not know (left out, counted, the first four named).

## Checks

- `node --test packages/client/test/presetCatalogue.test.ts`: walks the core catalogue (every stat up to 40
  levels, every starter and Daemon, every step on them, the rows a purchase opens) and fails when a build order
  cannot hold a step the shop offers. `packages/client/test/presetShare.test.ts`: the shared file.

- `node --test packages/protocol/test/presets.test.ts packages/accounts/test/presets.test.ts packages/server/test/presets.test.ts packages/client/test/presets.test.ts packages/client/test/autoBuy.test.ts packages/client/test/autoBuyMatch.test.ts`
  (`autoBuyMatch` is the scripted match on a real server: bulk purchase in the base, by hand, outside the base,
  the rest on return).
- `node packages/client/scripts/smokePresets.ts`: the editor, the tile, a quick match with auto-buy and the pause
  control in headless Chromium, with stills.
