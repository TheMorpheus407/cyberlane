# Writing scripts for Cyberlane

From a first orbwalker to a bot of your own. Every station ends at a script you can read in full in
`content/scripts`; the reference for everything used here is `docs/scripting/api.md`.

Scripts are Lua 5.4. They run in your client, once per command window, on what your player may know. Anything
a hand can do, a script may do: that is a rule of the game, not a loophole. What a script cannot do is know more
than you could, or act faster than the command window lets anybody act.

The Lua blocks below that start with `-- file: main.lua` are complete scripts. A test runs each of them as
written, in a staged scene that gives it something to do (`packages/script-host/test/tutorial.test.ts`), so they
are known to work with the code next to this file.

## 0. A package, and how to run it

A script is a folder with a manifest and Lua files:

```
content/scripts/my-first/
  manifest.json
  main.lua
```

```json
{
  "name": "my-first",
  "description": "My first script: it says where it stands.",
  "api": 1,
  "automation": "full",
  "main": "main.lua"
}
```

```lua
-- file: main.lua
function on_start(init)
  print("seat " .. init.seat .. " on team " .. init.team .. ", map " .. init.map.name)
end

function on_window(view)
  if view.window % 50 == 0 then
    local me = view.self
    print(string.format("%5.1f s: at %.0f, %.0f with %.0f Integrity and %d Credits", view.timeSeconds, me.x, me.y, me.integrity, me.credits))
  end
end
```

Run it against a TypeScript bot, headless, as fast as the machine goes:

```
node packages/league/src/cli/match.ts --map backstreet --mode 1v1 --a lua:my-first --b augments --no-log
```

The summary lists your script with what it printed, the VM instructions it used per window and its memory. If
it stops with an error you get the line and a stack trace, and the match goes on without it: that is what
happens in a real client too, where your hands take over.

To play with it yourself, load it into the game client: section 8 walks through the browser (loading or writing
a package, the levels of a room, the switches, what the match start locks).

Three callbacks are all there is: `on_start(init)` once, `on_event(event)` for everything you perceived in the
window that just ended, `on_window(view)` once per window. A window is three ticks, a tenth of a second.

## 1. The first orbwalker

An Operative does nothing by itself. `cyberlane.attack(target)` gives it a standing order: walk up to the target
and keep shooting. `cyberlane.move(x, y)` replaces that order with a walk. An orbwalker alternates the two: shoot
when the attack is ready, walk while it is not.

```lua
-- file: main.lua
local cl = require("cyberlane")

function on_window(view)
  local me = view.self
  if not me.alive then return end
  -- The nearest enemy unit in sight.
  local target, best
  for _, e in ipairs(cl.enemies()) do
    local d = (e.x - me.x) ^ 2 + (e.y - me.y) ^ 2
    if not best or d < best then target, best = e, d end
  end
  if not target then return end
  if me.attackReadyIn == 0 then
    cl.attack(target)
  else
    -- Walk a circle around the target while the attack recharges.
    local dx, dy = me.x - target.x, me.y - target.y
    cl.move(target.x + dy, target.y - dx)
  end
end
```

It works, and it gives attack time away. The reason is the one fact about timing you have to know:

> A command sent in a window is applied when the window ends. The view that shows its effect is the one after
> that. From "I decide" to "I see it done" are two windows.

So when the view says `attackReadyIn == 0`, the attack has been ready for up to a window already, and the order
you send now is applied a window later. That is three to six ticks lost on every shot. The cure is to send the
order one window *before* the attack is ready, and to send the move in the very next window, without waiting to
see the shot leave. `cyberlane.orbwalk` does exactly that:

```lua
-- file: main.lua
local cl = require("cyberlane")
local orbwalk = require("cyberlane.orbwalk")
local targeting = require("cyberlane.targeting")

local walker

function on_start(init)
  walker = orbwalk.new(init)
end

function on_window(view)
  local me = view.self
  local target = targeting.nearest(cl.enemies(), me.x, me.y)
  if not target then return end
  local dx, dy = me.x - target.x, me.y - target.y
  walker:step(view, target, { move = { x = target.x + dy, y = target.y - dx } })
end
```

In a staged test this version lands twenty attacks in twenty seconds, the Operative's full rate, while walking
more than sixty metres; the loop above lands fewer (`packages/script-host/test/assist.test.ts`). One window of standing per attack is what the
command pipeline costs everybody, hand or script.

Should you walk between shots at all? Against a unit with a shorter range, yes. Against another Operative, whose
shots home and whose range is yours, stepping back to the edge of your range only means that your next shot is
late whenever the other one steps back too. The example bots tried it and lost matches with it; their pilot
stands and shoots (`kite = false` in `content/scripts/common/pilot.lua`). Measure before you believe a habit
from another game.

## 2. Last hits

A Drone pays its Credits to whoever lands the killing blow. "Shoot the Drone that is low" is the obvious rule
and a bad one: your shot needs a window to be ordered and time to fly, and the Drone is being shot by your own
Drones meanwhile. The question is what its Integrity will be *when your shot arrives*.

Everything needed to answer is in the view and in the published numbers: the shots in flight (entities of kind
`projectile` with a `targetId`), who is attacking whom (`targetId` of Drones and towers), how hard and how often
each attacker hits (`init.balance`), and when each last fired (the `attack` events). `cyberlane.lasthit` adds it
up:

```lua
-- file: main.lua
local cl = require("cyberlane")
local lasthit = require("cyberlane.lasthit")
local orbwalk = require("cyberlane.orbwalk")
local targeting = require("cyberlane.targeting")

local forecast, walker

function on_start(init)
  forecast = lasthit.new(init)
  walker = orbwalk.new(init)
end

function on_window(view)
  forecast:update(view) -- every window: it learns each attacker's rhythm from the events
  local me = view.self
  if not me.alive then return end
  local reachable = {}
  for _, e in ipairs(cl.enemies("drone")) do
    if targeting.in_reach(me, e) then reachable[#reachable + 1] = e end
  end
  -- The Drone my shot, ordered now, will kill. hold = true: never walk for it.
  local kill = forecast:pick(view, reachable)
  if kill then walker:step(view, kill, { hold = true }) end
end
```

This is the heart of `content/scripts/assist-orbwalk`, the first of the assist scripts: scripts that play one
part of the game for you while you play the rest. Read its `main.lua` for the full order of decisions: last hit,
then hold fire if one is coming up (`forecast:can_spare`), then a deny (`cl.deny` attacks one of your own Drones,
so that the enemy gets only the reduced share), then, if you want it, shots at Operatives.

Its manifest asks for the level `noMovement`. A script's level is what it is permitted to send:

| Level | May send |
|---|---|
| `base` | purchases |
| `noMovement` | everything except movement; attacks only at targets in range |
| `full` | everything |

and next to the levels the player has four switches (movement, attack, programs, shop), a pause for everything,
and one second of priority for whatever the hand does. `cyberlane.control()` shows the state; a command that was
held back returns `false` with the reason and comes back as a `blocked` event.

## 3. Dodging

What can be dodged is what the view shows coming:

- a shot of a Program in flight: an entity with `vx`, `vy`, `radius` and `rangeLeft`;
- a wind-up: an enemy Operative with `casting`, which names the Program and the aim point, and whose public
  build says what that Program does;
- an announced ground hit: a zone of kind `telegraph` with `ticksLeft`;
- a zone that is already there.

What cannot be dodged: a cast on a unit, a homing shot, and anything fired from the fog before it enters your
team's vision. That is the balance of the game. Casts on a unit are expensive because they cannot be dodged;
skillshots are cheap because they can.

"Will it hit me" depends on the command window again. If you send a move now, you keep doing what you were doing
for one window, and only then walk. `cyberlane.dodge` replays that against the path of the threat tick by tick,
with the same hit tests the rules core applies, and searches the nearest point that gets you out:

```lua
-- file: main.lua
local cl = require("cyberlane")
local dodge = require("cyberlane.dodge")

local dodger

function on_start(init)
  dodger = dodge.new(init, { min_value = 20 })
end

function on_window(view)
  local x, y, threat = dodger:react(view)
  if x then
    cl.move(x, y)
    cl.log("stepping out of " .. (threat.program or "something"))
  end
end
```

This is `content/scripts/assist-dodge`. In staged scenes it gets out exactly where a way out exists: the test
tries sixty-four straight walks per case as an oracle and compares (`packages/script-host/test/dodge.test.ts`).

`min_value` is the important line. A script that dodges everything gives up a last hit, a shot or a channel
for every scratch. `dodge.value` estimates what a hit would cost from the Program's definition and your
defences; below the threshold the hit is taken. `bot-ghost` dodges everything (`dodge = 0`) and shows what that
costs; the other bots take anything under forty points.

If your script also moves for its own reasons, ask the dodger before you send an order
(`dodger:blocks(view, x, y)`, `dodger:blocks_stop(view)`), or the window after the dodge you walk straight back in.

## 4. Programs: reading, casting, combos

Builds are public. `view.players[i].build.programs` holds every player's Program definitions, yours included, as
tables of blocks. `cyberlane.programs` reads them:

```lua
-- file: main.lua
local cl = require("cyberlane")
local programs = require("cyberlane.programs")

local told = {}

function on_window(view)
  -- Once per enemy Program: what it is.
  for _, player in ipairs(cl.players("enemy")) do
    for _, def in ipairs(player.build.programs) do
      local key = player.seat .. ":" .. def.id
      if not told[key] then
        told[key] = true
        local d = programs.describe(def, programs.stats(player, cl.init.balance))
        print(string.format("seat %d has %s: %s, needs %s, reaches %.1f m, about %.0f damage, holds for %.1f s",
          player.seat, def.id, d.kind, d.aim, d.range, d.damage, d.control.hold))
      end
    end
  end
end
```

Casting is three functions, one per kind of aim: `cl.cast(id)`, `cl.cast_target(id, unit)`,
`cl.cast_point(id, x, y)`; `programs.aim(def)` says which one a Program needs. A cast and an attack share the one
action of a window.

A skillshot at a walking target has to be led. The view is a snapshot; velocities are something you remember
from the last window. `cyberlane.track` does the remembering:

```lua
-- file: main.lua
local cl = require("cyberlane")
local programs = require("cyberlane.programs")
local resources = require("cyberlane.resources")
local track = require("cyberlane.track")

local tracker

function on_start(init)
  tracker = track.new(init)
end

function on_window(view)
  tracker:update(view)
  local me = view.self
  -- Every line shot I own, at the first enemy Operative in its range.
  for _, def in ipairs(me.build.programs) do
    local line = programs.find(def, "del.line")
    if line and resources.ready(view, def.id) then
      for _, foe in ipairs(cl.enemies("operative")) do
        if (foe.x - me.x) ^ 2 + (foe.y - me.y) ^ 2 <= line.range ^ 2 then
          -- The shot leaves after the wind-up and one command window.
          local delay = programs.cast_time(def) + cl.seconds(cl.init.windowTicks)
          local x, y = tracker:aim(me, foe, line.speed, delay)
          cl.cast_point(def.id, x, y)
          return
        end
      end
    end
  end
end
```

Leading helps against a target that walks straight. Against one that dodges, a skillshot from too far is a
wasted charge. The distance from which a walking target can no longer step out is a sum over published numbers
(`tactics.safe_distance` in `content/scripts/common/tactics.lua`; the price function does the same sum).
`bot-needle` fires its fast shot only from inside that distance, or at a target that stands, casts or is held.

**Combos.** Control first, then the skillshot into a target that cannot walk. `cyberlane.combo` sends each cast
at the earliest moment it will work: the follow-up goes out as soon as it would *arrive* inside the stun, which
after an instant stun is the next window, long before the view shows the stun. `content/scripts/assist-combo`
finds the combo in your build by itself; `bot-snare` shows the careful variant after a skillshot that may miss
(`confirm = true`: wait until the view shows the root).

```lua
local combo = require("cyberlane.combo")
local sequence = combo.new({ { program = "lock" }, { program = "lance", needs = "held" } })
-- when you decide to go:   sequence:start(enemy)
-- every window after that: if sequence:active() then sequence:step(view, tracker) end
```

## 5. Shopping with price quotes

There is no price list. A build has one price, P(E), over everything in it, and a purchase replaces the whole
build for `max(0, P(new) - P(old))` Credits. What a thing costs depends on what you own: Fire Rate is dearer on
a build with on-hit Daemons, a stun raises the price of every skillshot next to it.

So a script asks. `cl.price(build)` answers at once from the public price function; `cl.quote(build)` asks the
rules core, which also knows about reservations, and answers with a `quote` event. `cl.commit(build, quote)` buys,
bound to the revision and cost you were told, so that you are never charged another price than the one you saw.

```lua
-- file: main.lua
local cl = require("cyberlane")
local shop = require("cyberlane.shop")

local asked = false

function on_window(view)
  if asked or not view.self.canShop then return end
  asked = true
  local build = cl.build() -- a copy of my build; the one in the view is read-only
  for _, id in ipairs({ "weapon", "fireRate", "integrity", "plating", "mobility" }) do
    print(string.format("one level of %-9s costs %4d Credits now", id, shop.cost(view, shop.with_augment(build, id))))
  end
  -- Buy the cheapest of them.
  local best = shop.cheapest(view, { shop.with_augment(build, "weapon"), shop.with_augment(build, "plating") })
  if best then cl.commit(best) end
end
```

**Buying against the other team.** Every player's build is public, so a script can read what is coming at it and
buy the answer. This one compares the damage of the enemies' Programs by type with their basic attacks (always
Kinetic) and buys Firewall against Tech, Plating against Kinetic, and Control resilience first once the enemies'
stuns and roots hold for most of a second. It decides again after every purchase, so the answer changes when the
other team rebuilds:

```lua
-- file: main.lua
local cl = require("cyberlane")
local programs = require("cyberlane.programs")
local shop = require("cyberlane.shop")

-- What the other team does to me per fight, read from its public builds.
local function threat()
  local tech, kinetic, hold = 0, 0, 0
  for _, p in ipairs(cl.players("enemy")) do
    local stats = programs.stats(p, cl.init.balance)
    kinetic = kinetic + stats.weaponPower * stats.attacksPerSecond -- a second of basic attacks
    for _, def in ipairs(p.build.programs) do
      for _, node in ipairs(programs.find_all(def, "dmg.direct")) do
        local amount = programs.amount(node.amount, stats)
        if node.type == "kinetic" then kinetic = kinetic + amount elseif node.type ~= "override" then tech = tech + amount end
      end
      hold = hold + programs.control(def).hold
    end
  end
  return tech, kinetic, hold
end

local bought = -1 -- build revision of the last purchase

function on_window(view)
  local me = view.self
  if not me.canShop or me.revision == bought then return end
  local tech, kinetic, hold = threat()
  local want = tech > kinetic and "firewall" or "plating"
  if hold >= 0.75 and (me.build.augments.resilience or 0) < 4 then want = "resilience" end
  local build = shop.with_augment(cl.build(), want)
  local cost = shop.cost(view, build)
  if cost and cost <= me.credits then
    print(string.format("%.0f Tech, %.0f Kinetic, %.1f s held: %s for %d", tech, kinetic, hold, want, cost))
    bought = me.revision
    cl.commit(build)
  end
end
```

The same reading works for anything in the shop: Programs too (`shop.with_program`, the catalogue's steps), a
counter to a dash, more range against a long reach. What the script cannot read is what the other team has not
bought yet, and what it holds in Credits.

`content/scripts/assist-shop` is a whole build order at the level `base`: a script that can do nothing but shop,
for a player who wants to keep both hands on the fight. Three of its steps are decided at the counter:

- **"Buy the targeted variant if it costs less than 400 more."** `shop.prefer(view, base, better, 400)`.
- **"Shrink the range until piercing is affordable."** `shop.fit(view, make, { 14, 12, 10, 8 })`.
- **"Rebuild once the build crosses a threshold."** A `replace` step with a `when` condition in the planner.

A warning from the example bots, which the league measured: a quote says what something costs, not what it is
worth. Two of the bots bought smaller Programs while they were poor and lost matches for it; the cheaper variant
stayed in the build for the rest of the match. Shrink to fit only what you will upgrade later.

Program definitions are plain tables. Three spellings are worth knowing: the slots `do`, `then` and `else` are
Lua keywords and are written `["do"] = { ... }`; an empty list is `{}`; and anything you take out of the view has
to be copied before you change it (`cl.copy`, `cl.build`, and the functions of `cyberlane.shop` copy for you).

## 6. A whole bot

A bot is a script at the level `full` that needs no hands. The ten in `content/scripts` share one frame,
`common/pilot.lua`, and differ in their build, their style and the tactics for their Programs. One window of the
pilot, top to bottom:

1. Remember (positions, the kill feed, who shot at me, when each attacker last fired).
2. Dead? Shop.
3. Something coming that is worth dodging? Step out.
4. On the way home (low, or rich enough to shop)? Walk or channel the Uplink, buy, heal, return.
5. Cast: at most one Program per window.
6. Neutral objectives (`common/objectives.lua`): a buff pickup close by, the Relay, the Wrecker.
7. Play the role: the lane (`common/lane.lua`) or the jungle (`common/jungle.lua`).

Objectives are decided from what the whole team sees (`view.objectives`, the positions and Integrity of allies,
the kill feed), so that every script of a team reaches the same answer about who goes without a word being said:
the nearest ally takes a pickup; the nearest fit ally captures the Relay, and as many defend it as the mast shows
attackers; up to three go for the Wrecker when they outnumber the enemy or bring it down fast enough to afford
its fire. The jungle role picks its next camp by worth per second: the camp's Credits plus a guess for its buff,
over the walk and the clear.

The lane is an ordered list of questions, each of which either gives this window's order or passes on: a tower
shoots at me and I cannot afford it; a wave with nothing between it and me; a last hit; the lane's objective; a
fight I should take; a structure; a last hit that is coming up; a deny; Drones to push; and otherwise a place
behind my foremost Drone. The order is the strategy. Changing it is the first thing to try.

The shortest bot is five lines, because the pilot does everything a bot without Programs needs:

```lua
local pilot = require("common.pilot")

return pilot.fly({ name = "mine", opening = {}, kit = {} })
```

with the pilot's files in the manifest:

```json
{
  "name": "bot-mine", "api": 1, "automation": "full", "main": "main.lua",
  "modules": ["common/pilot.lua", "common/lane.lua", "common/jungle.lua", "common/objectives.lua", "common/home.lua", "common/tactics.lua", "common/orders.lua"]
}
```

(A module path that starts with `common/` is taken from `content/scripts/common` when the package folder does
not have it. Once the package is locked, those files are part of it and of its hash like any other.)

From there:

- **A build.** `opening` is a list of shopping steps, `cycle` the Augments to buy round and round afterwards.
  Put the Program definitions in a `kit.lua` (every bot has one to read).
- **An order that follows the prices.** `common/orders.lua` holds, per team size and bot, the purchase order that
  the league found best under the prices in force (`npm run orders`); the pilot plays it in place of `opening`
  and `cycle` when the bot's name has an entry there and the bot hands over its Programs (`programs = kit`).
  A bot without an entry, like this one, plays what its `main.lua` says.
- **Tactics.** `kit = { { id = "needle", use = "shot" }, ... }` gives each Program one of the tactics in
  `common/tactics.lua`: shot, target, circle, nova, shield, heal, buff, gapclose, escape.
- **Something of its own.** `think = function(bot, view) ... end` runs before the tactics; `bot-snare` starts its
  combo there, `bot-lunge` dashes out of what it cannot walk out of, `bot-bulwark` raises its shield the moment
  a tower turns on it.
- **A style.** Numbers such as when to go home, how far behind the wave to stand, how much tower fire to accept.
  `DEFAULT_STYLE` in the pilot lists them.

The role comes from outside: `init.params.lane` and `init.params.role` (`"lane"` or `"jungle"`). On District the
league gives seat four of each team the jungle.

Or write your own frame from the helper library alone. The pilot is ordinary script code, about 250 lines; it
is there to be read and replaced.

### Is it any good? Measure.

```
node packages/league/src/cli/scripts.ts duel --map backstreet --mode 1v1 --seeds 1-15 --jobs 8 --a lua:bot-mine --b lua:bot-baseline
```

plays thirty matches with the sides swapped and prints who won, with last hits, denies, kills and casts per
match. `--b` can also be a TypeScript bot (`augments`, `poke`, `burst`, ...). Thirty matches separate 50 % from
70 %, not from 55 %; use more seeds for small differences.

To find out which habit of a bot is worth something, switch habits off one at a time. The pilot reads
`init.params.variant` for this, and the league passes it along:

```
... --a lua:bot-mine:nodeny --b lua:bot-mine
```

That is how the example bots lost their kiting (it cost matches), learned to deny only where
Credits are scarce (a deny is a good trade at 2 Credits per second of passive income and a bad one at 10), and
gave up two clever purchases. It is also how two plain mistakes were found: a build order that bought back a
Program it had just replaced, every time it went shopping, and a script that could not buy its next Program
because a definition it had read from the view did not survive being sent back.

`bot.doing` holds a word or two about what the lane logic decided in the window, for your own log.

### Limits

A script may use 2,000,000 VM instructions per window and 64 MB. The example bots use about 15,000 instructions
in an ordinary window and up to 850,000 in their worst (the search for a way out of several threats at once),
and less than 3 MB. The match summary prints both numbers for your script. The count is exact, so a script that
stays inside it in a test stays inside it in a match.

There is a clock as well, far behind the count: a window that takes seconds ends the script (two seconds in a
browser client, ten in the league). Counting instructions does not catch a script that sorts a hundred thousand
numbers a hundred times per window; the clock does. An ordinary window of the example bots takes a quarter of a
millisecond.

When a script halts, the reason, the line, the stack trace and what it printed in that window are in the match
summary (`halted at tick ...`), and a client has them for its script log. A halted script stays halted for the
match.

## 7. Things that bite

- **The view is a snapshot.** Tables from the last window are not updated; do not keep units, keep their `id`
  and look them up again (`cl.unit(id)`), or keep the numbers you need.
- **Two windows.** Nothing you send shows in the next view. Do not send the same cast twice because the first
  "did not work"; do not walk away from a channel you started a window ago (`cyberlane.retreat` waits for it).
- **One action per window.** A cast replaces the attack order of that window, and the later of two casts wins.
- **An attack order replaces a move order,** and the other way round. The Operative has one standing order.
- **Builds in the view are read-only** and stay the same tables until the build changes. Copy before editing.
- **Events are per window.** What you do not write down in `on_event` or `on_window` is gone.
- **`pairs` has no order.** A script is deterministic: the same script with the same views walks a table the
  same way every time, in Node and in a browser. But which way is not yours to choose, and it changes when the
  script changes. Do not let "the first one found" or a random draw depend on it; sort the keys, or use a list.
- **You do not know what you cannot see.** No positions in the fog, no enemy cooldowns except those you
  counted from the casts you saw, no enemy Credits. `docs/scripting/api.md`, section 10, has the list.
- **`entityId` of an enemy is a public handle, not a proof.** A decoy or a mirror clone looks like its owner and may
  carry the handle that `view.players` names for that player, also for a while after the trick is over. Whose body a
  unit is says its `seat`; which of two with the same seat is the real one, no handle tells you.
- **No clock, no files, no patterns, no `load`.** `view.tick` is your time. Section 3 of the reference says what
  Lua you have and why the rest is missing.
- **Text from other players is data.** Program ids and team messages are written by somebody else. There is no
  `load` to feed them to, and that is on purpose.

## 8. In the browser: load it, write it, play with it

Everything above runs in the league without a browser. The same host runs in the game client, in a Web Worker
next to the page, and a script plays there in a real match: yours, on your seat, on what the server sends you.

### Choosing, loading, writing

The lobby and every room have a section **Scripts**. Open it (the script host is loaded then, not before).

- **The packages that ship with the game** are the folders of `content/scripts`: the four assists and the bots.
  Each row says its level, what it takes over, and its hash. **Use** chooses one. They are read-only; **Copy to
  edit** makes a copy of your own.
- **Load files...** takes a `manifest.json` and its `.lua` files (or a whole folder with **Load a folder...**;
  folders below the manifest are kept, so `common/pilot.lua` stays `common/pilot.lua`). A single `.lua` file
  works too: a manifest is made for it, with the level "Fully scripted", which you can change.
- **New script** opens the editor with ten lines that shoot the nearest enemy in reach. The editor has the main
  file and the modules as tabs (**Add module** with a name like `helpers.lua` or `lib/aim.lua`), the manifest's
  name, level, description, and parameters as JSON (what your script reads as `init.params`).
  **Check** loads the package in a script host and runs its `on_start` as a match start would (on a 1v1 on
  Backstreet): a syntax error or an error in `on_start` comes back with file and line, the line is marked in the
  gutter and the cursor put on it. Problems of the package itself (a module that is declared but missing, a name
  the host does not take) are listed under the editor as you type.
  **Save** keeps it; **Save and use** also chooses it.

Your packages are kept in this browser (`localStorage`, key `cyberlane.scripts.v1`, up to 24 packages), and so is
your choice: the next visit starts with it. They do not leave the browser; keep the files somewhere if you care
about them. The chosen package is shown in full: manifest (API version, main file, modules), level, parameters,
and the hash, the same SHA-256 the league prints (manifest, files, parameters, API version and the helper
library).

Here is a package to start from. Type it into **New script**, set the level to "No movement", press **Check**,
then **Save and use**:

```lua
-- Shoots the nearest enemy in reach. Walking stays with your hand.
local cl = require("cyberlane")
local targeting = require("cyberlane.targeting")

function on_window(view)
  local me = view.self
  if not me.alive then return end
  local target = targeting.nearest(cl.enemies(), me.x, me.y)
  if target and me.attackReadyIn <= 3 then cl.attack(target) end
end
```

### Levels in a room

A room has an automation level, shown at its top:

| Room level | Packages that run |
|---|---|
| Human | none |
| Base scripts | `base` |
| No movement | `base`, `noMovement` |
| Fully scripted | all |

A free room starts with the level of its mode ("Fully scripted" in every scripted mode, "Human" in `4v4-human`)
and its host can set any of the four. A queue has the level of its mode on the server. The client loads and
starts only a package whose manifest stays within the room's level; one that asks for more is refused with a
sentence that names both levels, in the script section and again in the match, and you play by hand. Inside the
package's own level the host does the rest: a `noMovement` package's `move` never leaves it.

Be clear about what a level is worth. The official client keeps to it. The server cannot tell a hand from a
script, so somebody with a modified client can run anything in any room; only "Fully scripted" cannot be
cheated, because it permits everything, and that is why only it is rated. The lower levels are an agreement
between the people in the room.

The room shows every player's package: name, level and the start of the hash (the whole hash as a tooltip). That
line is what the player's client said, and it is labelled so: "as stated by the client, unverified". It lets
friends see that they run the same package; it proves nothing about a stranger.

### What the match start locks

When the match starts, the client copies the chosen package, hashes it and locks it:

- The script of this match is that copy. Nothing typed afterwards reaches it.
- Until the match is over the script section takes no change: no loading, no editing, no other choice. It shows
  what was locked, with the hash.
- The script host checks the hash of what it runs against the locked one and does not start on a difference.
- Reloading the page in a running match starts the locked choice again from `on_start`: what the script
  remembered is gone, as it would be after a crash.

### In the match

Bottom left is the script panel:

- the package, its level and the start of its hash;
- the state: **running**, **paused**, or **halted** with the reason in a sentence and, where the error names
  it, file and line (`main.lua, line 8: attempt to index a nil value`). A halted script stays halted for the
  match; your hands are not affected by any of it;
- the instruction budget of the last window, of 2,000,000, and the milliseconds it took;
- **X** (or the button): the master pause. The script is not run at all until X is pressed again; it wakes with
  the view of that moment;
- a switch each for **Movement**, **Attack**, **Programs** and **Shop**: off drops the script's commands of that
  domain. Domains the package's level does not permit are struck through;
- a yellow line while **your hand has priority**, with the seconds left;
- how many commands the script sent and how many of them the server put into the command window of the view
  they answer; the time from the arrival of a view to the commands on their way;
- the last lines the script printed. `print` is your debugger here.

Your hand and the script share the Operative by the rule of section 8 of the reference: a command of yours has
priority for a second in its domain. With an assist that only attacks, the client adds one thing so that the
two do not fight over the figure. An Operative has one standing order, so a script's attack replaces your walk.
The client remembers the walk (or the attack) you ordered and gives it again when the script's shot has left:
you click once, the orbwalk assist takes its last hits on the way, and the Operative still arrives where you
sent it. At the level "No movement" the client also ends the script's attack with a stop if you had ordered
nothing, so that the Operative does not run after a target that walks away.

### Timing in a client

A script in a client lives in real time. The view of a window arrives; the script has the rest of that window
(100 ms in the scripted modes, less the way there and back) to answer. Its commands are sent the moment the
answer is back on the page. Measured in the smoke run, on a local server: about a millisecond from the arrival of
a view to the commands on their way, and the example bots need well under a millisecond per window in the
worker. So in practice a command lands in the window it was decided for, and the panel counts it. If the page
was busy or the script slow and the next view came first, the answer is one window late: it is still sent (your
script remembers that it cast), lands one window on and is counted. An answer two windows late is dropped. A
worker that does not answer for two seconds is stopped, and the script counts as halted.

A script cannot see the client's prediction and does not need it: the view is the server's, to the field.

Pings and team messages of a script (`cyberlane.ping`, `cyberlane.say`) are not carried to team mates' clients
yet; the server has no message for them. `say` shows in your own script log.

## 9. Keys of your own

A script can wait for you. The manifest names actions and a default key for each; in a match the client sends
the press and the release of such a key to your script, as a `key` event of the next window. Nothing else sees
it: the key goes to your own script only, and what the script does about it are ordinary commands that the level,
your switches, your hand's priority and the rules core check like any other.

```json
{
  "name": "my-engage", "api": 1, "automation": "full", "main": "main.lua",
  "keys": [{ "id": "engage", "key": "Space", "title": "Engage the nearest enemy Operative" }]
}
```

```lua
-- file: main.lua
local cl = require("cyberlane")
local targeting = require("cyberlane.targeting")

local target -- handle of the enemy the key named

function on_event(event)
  if event.type == "key" and event.action == "engage" and event.down then
    local me = cl.self()
    local foe = targeting.nearest(cl.enemies("operative"), me.x, me.y)
    target = foe and foe.id
  end
end

function on_window(view)
  local foe = target and cl.unit(target)
  if not foe then
    target = nil
    return
  end
  if view.self.targetId ~= foe.id then cl.attack(foe) end
end
```

The key list in the settings shows the package's actions under the game's own keys; a click on one rebinds it,
and the choice is kept per package in the browser. Keys are named as the browser names them (`KeyboardEvent.code`:
`"Space"`, `"KeyV"`, `"Digit7"`), so they sit at the same place on every keyboard layout. In a match with the
package its keys come before the game's (Space centres the camera otherwise; the key list says so next to the
row). While the script is paused or halted a key does nothing at all; it is not kept for later.

`event.down` is false for the release, so a key can also mean "while held". A key is input like a click, and the
rules for your hand stay as they are: a walk you order by hand still holds the script's walking for a second, and
a script at the level "No movement" still cannot walk because you pressed something.

`content/scripts/assist-combo` has two: Space sends everything at the nearest enemy Operative (the combo when it
is ready, each Program when the target is in its range, the attack in between), V walks the lane to the next
enemy structure and fights on the way until you press it again or walk by hand.

## 10. Drawing for your own eyes

A script can show you what it thinks: a ring on the ground, a line, a marker on a unit, a short text on the
screen, on the map or under a unit. Only you see it. Drawings never leave your client, never reach the server or
another player, and never enter the match or its hash; the game draws them faintly under its own rings,
telegraphs and health bars, and takes them away when your script is paused or stops.

```lua
-- file: main.lua
local cl = require("cyberlane")
local targeting = require("cyberlane.targeting")

function on_window(view)
  local me = view.self
  if not me.alive then return end
  -- Your attack range, drawn again every window under the same key: one ring that follows you.
  cl.draw_ring(me, me.attackRange, { key = "range", color = "cyan", seconds = 0.3 })
  local foe = targeting.nearest(cl.enemies("operative"), me.x, me.y)
  if not foe then return end
  cl.draw_marker(foe, { key = "target", color = "red", seconds = 0.3 })
  cl.draw_line(me, foe, { key = "aim", color = "red", seconds = 0.3 })
  if targeting.in_reach(me, foe) then cl.draw_text("IN RANGE", "top", { key = "state", color = "red", seconds = 0.3 }) end
end
```

Every drawing lives for `seconds` (0.5 if you say nothing, 10 at most) and is then gone by itself. A `key` makes
it replace your last drawing with the same key, which is how a script that draws every window keeps one ring
instead of a stack of them; `cyberlane.draw_clear(key)` takes one away at once, `draw_clear()` all. A window
passes twelve new drawings and the screen holds 32 (the oldest gives way); what is over the twelve comes back
as a `blocked` event. Colours are white, cyan, green, yellow, orange, red, violet or `"#rrggbb"`. A drawing on a
unit follows it and waits while it is out of sight.

Whatever the game draws comes over a script's drawing: a text at a place on the screen can disappear under an
announcement or a name tag, which is why the examples write under their own Operative. `assist-combo` draws its
attack range, brackets the target of an engage and writes ENGAGE or PUSH under your Operative while one of its
keys is at work.
