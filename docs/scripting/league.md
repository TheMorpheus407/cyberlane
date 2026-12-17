# The example scripts in the league

First measurements of the ten bot scripts of `content/scripts`: do they finish matches, how do the ported ones
compare with the TypeScript bots they were ported from, how do the ten compare with each other, and how fast
does a match of scripts run. Taken on 2026-11-16 with the content and the code of that day; every table is the
output of one command and comes out the same when the command is run again:

```
npm run scripts -- finish --map district --mode 4v4 --seeds 1-10 --jobs 8 --verify
npm run scripts -- versus --map backstreet --mode 1v1 --seeds 1-15 --jobs 8
npm run scripts -- table  --map district --mode 4v4 --seeds 1-2 --jobs 8
npm run scripts -- speed  --map district --mode 4v4 --seeds 1
npm run scripts -- duel   --map backstreet --seeds 1-15 --jobs 8 --a lua:bot-mire:nododge --b zone
```

A bot type is a build of `@cyberlane/botclient` or `lua:<package>[:<variant>]`.

How much a rate says: with 30 matches an even pair lands between 33 % and 67 % in 19 of 20 runs, with 10
matches between 20 % and 80 %, with 4 anywhere. Read the tables with that in mind; several cells below look
like findings and are not.

## 1. Every script finishes its matches

Ten seeds per map, five matches per seed, so that every script plays in every seed; each match replayed from its
command log and compared tick for tick.

| | Backstreet 1v1 | District 4v4 |
|---|---|---|
| Matches | 50 | 50 |
| Ended with a destroyed Core | 50 | 50 |
| Scripts halted | 0 | 0 |
| Replays identical | 50 | 50 |
| Match length | 9.4 to 17.3 min | 16.3 to 32.6 min |
| VM instructions per window, mean over a match | 6,500 to 11,900 | 11,100 to 21,000 |
| VM instructions per window, peak (limit 2,000,000) | 243,000 | 718,000 |
| Memory of a script, peak (limit 64 MB) | 1.4 MB | 2.3 MB |

On District the fourth seat of each team plays the jungle, the first the solo lane, the other two the duo lane.

## 2. Each ported script against its TypeScript model

Eight of the ten are ports of builds of `packages/botclient`. A port that plays its model's build should win
about half of its matches against it; a rate far from that points at a mistake in the port, or at a habit of
the script that the model does not have. Sides swapped, same seeds for all. Last hits, denies, kills and casts
are per match and team, script to model.

Backstreet 1v1, 30 matches each:

| Script | Model | Script wins | Model wins | Rate | Last hits S:M | Kills S:M | Casts S:M |
|---|---|---|---|---|---|---|---|
| needle | poke | 16 | 14 | 53 % | 114:94 | 2:3 | 75:91 |
| lockdown | burst | 16 | 14 | 53 % | 121:93 | 2:2 | 53:59 |
| stinger | onhit | 19 | 11 | 63 % | 93:81 | 2:1 | 20:20 |
| bulwark | tank | 23 | 7 | 77 % | 94:78 | 0:0 | 57:62 |
| lunge | assassin | 16 | 14 | 53 % | 96:80 | 5:4 | 25:25 |
| mire | zone | 8 | 22 | 27 % | 117:102 | 0:1 | 58:66 |
| ghost | dodger | 14 | 16 | 47 % | 107:99 | 1:1 | 0:0 |
| baseline | augments | 18 | 12 | 60 % | 108:98 | 1:1 | 0:0 |

District 4v4, 10 matches each. Here the script's team plays four lanes like its model (variant `lanes`),
because the TypeScript builds have no jungler and four laners against three is another comparison:

| Script | Model | Script wins | Model wins | Rate | Last hits S:M | Denies S:M | Kills S:M | Casts S:M |
|---|---|---|---|---|---|---|---|---|
| needle | poke | 6 | 4 | 60 % | 451:345 | 61:0 | 14:15 | 526:640 |
| lockdown | burst | 5 | 5 | 50 % | 447:335 | 79:0 | 14:15 | 371:407 |
| stinger | onhit | 3 | 7 | 30 % | 403:350 | 58:0 | 9:11 | 157:157 |
| bulwark | tank | 9 | 1 | 90 % | 292:221 | 37:0 | 1:3 | 309:352 |
| lunge | assassin | 5 | 5 | 50 % | 252:195 | 47:0 | 16:14 | 136:135 |
| mire | zone | 2 | 8 | 20 % | 620:514 | 80:0 | 8:14 | 524:569 |
| ghost | dodger | 7 | 3 | 70 % | 367:295 | 47:0 | 8:8 | 0:0 |
| baseline | augments | 1 | 9 | 10 % | 365:317 | 48:0 | 8:9 | 0:0 |

The same two lists were played once before, with the scripts' random style numbers drawn in another order (see
"Determinism" in `packages/script-host/README.md`). That is a second sample of the same bots:

| Script | Backstreet, earlier | District, earlier | District, both runs |
|---|---|---|---|
| needle | 19 of 30 | 9 of 10 | 15 of 20 |
| lockdown | 15 of 30 | 3 of 10 | 8 of 20 |
| stinger | 20 of 30 | 4 of 10 | 7 of 20 |
| bulwark | 23 of 30 | 6 of 10 | 15 of 20 |
| lunge | 21 of 30 | 4 of 10 | 9 of 20 |
| mire | 9 of 30 | 2 of 10 | 4 of 20 |
| ghost | 16 of 30 | 4 of 10 | 11 of 20 |
| baseline | 19 of 30 | 6 of 10 | 7 of 20 |

What the tables say:

- **On Backstreet the ports are level with their models or ahead, except one.** 130 of 240 matches (54 %;
  142 of 240 in the earlier run). Outside what an even pair gives are bulwark, above, and mire, below, in both
  runs.
- **The scripts farm better everywhere.** 8 to 30 % more last hits on Backstreet, 15 to 33 % more on District,
  and denies on District, where Credits are scarce (their models deny nothing there). That is the last-hit
  forecast and the orbwalker.
- **On District that does not turn into wins.** 38 of 80 (48 %) in this run and 38 of 80 in the earlier one.
  Single pairs swing between the runs by more than the bots can differ (baseline 6 of 10, then 1 of 10): ten
  matches say nothing about a pair. Over both runs needle and bulwark are ahead of their models and mire is
  behind; for the other five 20 matches do not decide. More farm with an even win rate says the scripts lose
  something elsewhere. They hold their fire for last hits and they leave zones and shots, while four TypeScript
  bots that simply shoot push the lane; where exactly the time goes has not been measured.
- **Mire is a faulty port, and the fault is not found.** It loses on both maps in both runs, with more last hits
  and, in the one match looked at, more Credits than its model (15,261 against 13,730, and its Core fell).
  Build, kit and casting rules are the same as the model's. Two suspects were measured in the earlier run and
  cleared: without dodging it won 11 of 30, without holding fire for last hits 3 of 30. It casts a little less
  than its model and dies more often.

Mistakes this comparison did find, all fixed: a build order that bought back a Program it had just replaced
(needle won 0 of 40); empty tables in a Program definition that came back from Lua as lists and made builds
unbuyable; a dodger that held its position forever; attacks withheld inside zones not worth leaving; kiting at
the edge of the attack range (lost fights; now off); denies in modes with high passive income (now only where
a deny is worth four seconds of income or more); two purchases that shrank a Program to fit the purse.

## 3. The ten scripts against each other

Every pair, sides swapped. Kills, deaths, last hits, denies and casts are per match and team.

Backstreet 1v1, seeds 1 to 5, 450 matches (10 per pair, 90 per script):

| Script | Wins | Rate | Kills | Deaths | Last hits | Casts | Minutes |
|---|---|---|---|---|---|---|---|
| baseline | 77 | 86 % | 1.6 | 1.1 | 95 | 0 | 12.1 |
| ghost | 73 | 81 % | 2.1 | 1.0 | 96 | 0 | 12.6 |
| lockdown | 68 | 76 % | 2.8 | 1.4 | 99 | 41 | 13.7 |
| bulwark | 56 | 62 % | 0.1 | 1.7 | 86 | 45 | 12.3 |
| lunge | 42 | 47 % | 4.1 | 1.2 | 104 | 34 | 13.5 |
| mire | 36 | 40 % | 0.7 | 2.4 | 106 | 50 | 14.2 |
| ram | 34 | 38 % | 0.7 | 1.9 | 93 | 43 | 12.9 |
| snare | 28 | 31 % | 2.3 | 1.4 | 95 | 32 | 13.6 |
| needle | 22 | 24 % | 1.6 | 2.3 | 99 | 70 | 13.9 |
| stinger | 14 | 16 % | 1.0 | 2.5 | 94 | 16 | 13.6 |

Wins of the row's script against the column's, in percent of their ten matches:

| | needle | lockdown | stinger | bulwark | lunge | mire | ghost | baseline | snare | ram |
|---|---|---|---|---|---|---|---|---|---|---|
| needle | - | 30 | 70 | 0 | 30 | 40 | 0 | 0 | 30 | 20 |
| lockdown | 70 | - | 100 | 80 | 70 | 90 | 40 | 40 | 90 | 100 |
| stinger | 30 | 0 | - | 10 | 40 | 0 | 10 | 0 | 20 | 30 |
| bulwark | 100 | 20 | 90 | - | 100 | 80 | 10 | 0 | 100 | 60 |
| lunge | 70 | 30 | 60 | 0 | - | 80 | 30 | 30 | 50 | 70 |
| mire | 60 | 10 | 100 | 20 | 20 | - | 20 | 10 | 60 | 60 |
| ghost | 100 | 60 | 90 | 90 | 70 | 80 | - | 40 | 100 | 100 |
| baseline | 100 | 60 | 100 | 100 | 70 | 90 | 60 | - | 100 | 90 |
| snare | 70 | 10 | 80 | 0 | 50 | 40 | 0 | 0 | - | 30 |
| ram | 80 | 0 | 70 | 40 | 30 | 40 | 0 | 10 | 70 | - |

District 4v4, seeds 1 and 2, 180 matches (4 per pair, 36 per script). A team is four copies of one script:
solo lane, two in the duo lane, one in the jungle.

| Script | Wins | Rate | Kills | Deaths | Last hits | Denies | Casts | Minutes |
|---|---|---|---|---|---|---|---|---|
| lockdown | 33 | 92 % | 13.0 | 5.6 | 348 | 59 | 255 | 22.5 |
| ghost | 26 | 72 % | 8.7 | 6.1 | 328 | 47 | 0 | 20.8 |
| lunge | 24 | 67 % | 15.1 | 5.3 | 313 | 54 | 172 | 20.3 |
| baseline | 24 | 67 % | 7.2 | 6.3 | 313 | 47 | 0 | 20.0 |
| ram | 15 | 42 % | 5.2 | 9.7 | 313 | 0 | 253 | 21.2 |
| mire | 14 | 39 % | 5.6 | 10.4 | 371 | 48 | 292 | 25.1 |
| snare | 13 | 36 % | 12.9 | 6.6 | 367 | 62 | 221 | 24.3 |
| needle | 12 | 33 % | 8.9 | 10.2 | 357 | 51 | 424 | 24.7 |
| bulwark | 12 | 33 % | 1.5 | 11.4 | 310 | 47 | 293 | 21.4 |
| stinger | 7 | 19 % | 4.7 | 10.9 | 301 | 52 | 111 | 21.4 |

Wins of the row's script against the column's, in percent of their four matches:

| | needle | lockdown | stinger | bulwark | lunge | mire | ghost | baseline | snare | ram |
|---|---|---|---|---|---|---|---|---|---|---|
| needle | - | 0 | 100 | 50 | 0 | 50 | 50 | 0 | 50 | 0 |
| lockdown | 100 | - | 100 | 75 | 75 | 100 | 75 | 100 | 100 | 100 |
| stinger | 0 | 0 | - | 75 | 0 | 0 | 0 | 25 | 25 | 50 |
| bulwark | 50 | 25 | 25 | - | 25 | 75 | 0 | 0 | 75 | 25 |
| lunge | 100 | 25 | 100 | 75 | - | 100 | 0 | 50 | 75 | 75 |
| mire | 50 | 0 | 100 | 25 | 0 | - | 50 | 25 | 50 | 50 |
| ghost | 50 | 25 | 100 | 100 | 100 | 50 | - | 50 | 75 | 100 |
| baseline | 100 | 0 | 75 | 100 | 50 | 75 | 50 | - | 75 | 75 |
| snare | 50 | 0 | 75 | 25 | 25 | 50 | 25 | 25 | - | 50 |
| ram | 100 | 0 | 50 | 75 | 25 | 50 | 0 | 25 | 50 | - |

Read the rows and the rates over all opponents; a single cell is ten matches or four.

What the tables say:

- **Three scripts lead on both maps, and two of them own no Program.** baseline, ghost and lockdown on
  Backstreet (86, 81, 76 %), lockdown, ghost, and baseline level with lunge on District (92, 72, 67 %). The
  order among the three is not settled: in the earlier run of the same list lockdown led on Backstreet with
  86 % ahead of ghost (79 %) and baseline (78 %).
- **Credits in Augments beat Credits in most Programs.** ghost and baseline buy nothing but Augments. On
  Backstreet each wins the majority of its matches against every one of the eight Program builds; on District
  against five or six of them, and each loses only to lockdown. Either Programs are priced above what they return, or these scripts use them worse than they
  use plain attacks. This table cannot tell the two apart. One number from the TypeScript side points at the
  builds: in an earlier run the model `zone` won 13 % of its matches against the model `augments`.
- **What can be dodged does not land on a script.** needle and snare are built on line shots (24 and 31 % on
  Backstreet, 33 and 36 % on District); every opponent in this table steps out of whatever geometry lets it
  step out of. lockdown's control and damage are cast on a unit and cannot be dodged. That is the premise of
  the price function (the targeted delivery is the expensive one), and against scripted opponents the table
  says the premium is too small, or the skillshot too dear: on District the build that pays it wins nine
  matches of ten.
- **Two builds change with the map.** bulwark is fourth in the 1v1 (62 %) and ahead of stinger only in the 4v4 (33 %, level with needle):
  a shield and a heal win a duel of attrition and do little for a team that has to kill. lunge is the other
  way round (47 % and 67 %): an assassin has more to do where there are four targets.
- **stinger** (on-hit Daemons on the basic attack) is last on both maps while it holds its own against its
  model (section 2): the build is weak, not the port.
- **Kills are not wins.** lunge has the most kills on both maps; bulwark hardly kills and is fourth in the
  1v1. Structures decide, and the 1v1 pays ten Credits a second whether or not anybody fights.
- **ghost against baseline is even** (40 % and 50 %). They differ in one number: ghost leaves everything that
  comes at it, baseline only what would cost forty points or more. Dodging every scratch buys nothing here.

**Is the jungler worth its lane?** Three duels on District, ten matches each, of a script's usual team (three
laners and a jungler) against the same script on four lanes (variant `lanes`):

| Script | Team with a jungler wins | Four laners win |
|---|---|---|
| baseline | 1 | 9 |
| lockdown | 3 | 7 |
| lunge | 6 | 4 |

(The table was measured before the neutral objectives got their rules.)

10 of 30 for the jungler. For a script without Programs the jungle is clearly the worse place; for the
others thirty matches do not decide. Whether that is the jungle's income or the way `common/jungle.lua` plays
it (it clears the camps of its half and visits a lane for 45 seconds after every three) is open, and it bears
on the table above: every team in it gave one seat to the jungle.

## 4. Speed

The same bot on every seat, one process, one match per bot type (ten scripts, eight TypeScript builds), on a
32-core desktop that other jobs were using at the same time. Measured twice; the second time the machine was
less busy:

| | Game minutes per second | Packing views | In Lua | Rules core and the rest |
|---|---|---|---|---|
| District 4v4, eight Lua scripts | 0.54 and 0.61 | 8 % | 81 to 82 % | 10 to 11 % |
| District 4v4, eight TypeScript bots | 6.2 and 10.4 | | | 100 % |
| Backstreet 1v1, two Lua scripts | 2.9 and 5.1 | 8 % | 76 to 78 % | 14 to 15 % |
| Backstreet 1v1, two TypeScript bots | 24 and 40 | | | 100 % |

By script, District, second measurement: from 0.46 (mire) to 0.95 (ghost, baseline) game minutes per second.
A match of eight scripts runs at an eleventh to a seventeenth of the speed of the TypeScript bots: 32 to 37
times real time instead of 370 to 620. On seven processes the 180 matches of the District table took 18
minutes, the 450 of the Backstreet table a little over three.

**The bottleneck is the Lua side, and about half of that is not the bots' thinking.** A window of one script
costs 0.31 ms on District: 0.03 ms to pack the view in the host and 0.28 ms inside the Lua state, for 15,000 VM
instructions on average. Of those, about 7,000 are spent turning the packed view into fresh Lua tables (every
unit, every field, every window), measured with a script that does nothing else; the bot's own logic is the
other half, and mire shows what happens when it grows (29,000 instructions, slowest). The rules core, which
is everything a match of TypeScript bots pays for, is a tenth.

What would help, in the order of what it buys:

1. **Views that are updated in place** instead of rebuilt: only what changed crosses the boundary, and a unit
   that stands still costs nothing. That removes most of the 7,000. The price is a rule for scripts (a table
   from the view is valid for one window) which the reference already states.
2. **Fields on demand**: a script reads a few of a unit's fields. A unit could be a thin table whose rarely
   used fields are fetched when asked for.
3. **Less work per window in the pilot**: the dodge search (the 700,000-instruction peaks) and the last-hit
   forecast run every window; both could skip windows in which nothing relevant changed.

None of this is done. For balance rounds the present speed means about a dozen District matches per minute on
eight processes, or about 150 Backstreet duels.

## 5. After balance round 1 (2026-11-16)

Sections 1 to 4 describe the scripts as they were on the morning of 2026-11-16 and are kept as measured. Balance
round 1 changed the scripts and added tools; its tables replace the ones above as
the reference.

- **The fault of mire is found, and it was not mire's.** The pilot cast nothing on the way home: a bot that
  turned to leave held its fire until it stood in its base. The TypeScript bots cast what lands for certain while
  they leave, a stun on the chaser first. `common/tactics.lua` now does the same (`tactics.retreat`: the kit's
  escape, then casts on a unit, the area around the bot, a ground area, a shot from inside its safe distance,
  the shield; never a heal, a gap closer or a cast into a wave), and `common/home.lua` calls it. The style
  `flee = false` and the variant `noflee` give the old behaviour. Measured on Backstreet, 80 matches each: mire
  against its model `zone` wins 46 % (95 % interval 36 to 57 %) with the change and 14 % (8 to 23 %) without;
  each script against its old self: lockdown 68 % (57 to 77 %), mire 63 % (52 to 72 %), snare 59 %, bulwark
  56 %, needle 54 %, ram 53 %, lunge 50 %, stinger 50 %. No script got worse; the three with control or damage
  that cannot be dodged gained most.
- **A generic script plays any build.** `content/scripts/bot-generic` takes a build as its parameter and reads
  every range, shape and effect from the Program definitions (`common/generic.lua`). The league puts it on a
  seat as `gen:<build>`. Against the hand-written script with the same build it wins 51 % (lockdown's build),
  45 % (needle's), 57 % (mire's), 56 % (lunge's) and 36 % (bulwark's; 27 to 47 %) of 80 matches each: level with
  four of five, and behind on the shield-and-heal build, which it plays worse than the script written for it.
- **Commands.** `npm run scripts -- --help` lists the tasks (it used to start the completion run and look as
  if it hung). New: `table` prints the 95 % interval of every rate and the share of matches inside the target
  length; `confirm --in <builds>` plays the builds of a search with the generic script against the ten example
  scripts; `probes` plays one purchase at a time against the Augments it displaces; `--journal <file>` makes any
  task resumable; `npm run yardstick -- --out <dir>` runs both tables with fixed seeds; `npm run anatomy -- --a
  <type> --b <type>` shows where the damage to structures and Drones came from.

## 6. After balance round 2 (2026-11-16)

What changed for the scripts and the league:

- **Purchase orders follow the prices.** `content/scripts/common/orders.lua` (written by `npm run orders --
  --write` from `content/scripts/orders.json`) holds, per team size and bot, the order that the league found
  best under the prices in force; `pilot.order` plays it in place of the `opening` and `cycle` of the bot's
  `main.lua`. The variant `handorder` plays the order as written. A bot hands its Programs to the pilot
  (`programs = kit`) so that an order can name them by id.
- **The dodger reads classes and weighs zones.** A zone, a shot or an announced hit that a public definition says
  cannot touch an Operative is no threat; a zone that lies on the bot is left only if staying would cost all it
  has (`dodge.ZONE_SHARE`, measured), and the bot no longer freezes its orders while it stands in one. The
  variant `olddodge` is the dodger as it was.
- **The Uplink is innate** where `balance.innateUplink.enabled` says so: `retreat.uplink` finds it, the bots do
  not buy one.
- **Commands.** `npm run orders`, `npm run meta`, `npm run fit`; the bot type `ord:<script>:<build>` (an example
  script with the purchase order of a build from `--in`); `confirm --variant <words>`.
