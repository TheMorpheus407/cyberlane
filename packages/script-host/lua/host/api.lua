-- The public scripting API: local cl = require("cyberlane")
--
-- Reading: everything comes from the view of the current window, which is what your player may know and
-- nothing more. Acting: every function below queues one command; the host passes the commands of a window on
-- together, and the rules core checks each one exactly as it checks a hand's input.
--
-- Lines that start with three dashes are the reference: docs/scripting/api.md is generated from them, and a
-- test fails if a function of this module has none.
local H = ...

local type, pairs, error, tostring = type, pairs, error, tostring
local sqrt = math.sqrt

local cl = {}

--- cyberlane.API_VERSION
--- Version of this API. A manifest names the version it was written for.
cl.API_VERSION = 1

--- cyberlane.init
--- What you know before the match, the same table `on_start` receives: seat, team ("A" or "B"), slot (index
--- within the team), teamSize, tickRate (ticks per second), windowTicks (ticks per command window), map
--- (walkable shapes, bases, lanes, structures, camps, cover), balance (the published numbers in effect), mode,
--- params (what was fixed with the package, for example the role), level (your automation level) and
--- package (name, version, hash).
cl.init = H.init

-- ---- reading -----------------------------------------------------------------------------------------------------

--- cyberlane.view() -> view
--- The view of the current window, the same table `on_window` receives. See "The view" for its fields.
function cl.view()
  return H.view
end

--- cyberlane.self() -> self
--- Your own Operative in full (view.self).
function cl.self()
  return H.view.self
end

--- cyberlane.tick() -> ticks
--- Current simulation tick. There are `cyberlane.init.tickRate` ticks in a second.
function cl.tick()
  return H.view.tick
end

--- cyberlane.time() -> seconds
--- Match time in seconds.
function cl.time()
  return H.view.timeSeconds
end

--- cyberlane.seconds(ticks) -> seconds
--- Converts ticks to seconds.
function cl.seconds(ticks)
  return ticks / H.init.tickRate
end

--- cyberlane.ticks(seconds) -> ticks
--- Converts seconds to ticks (not rounded).
function cl.ticks(seconds)
  return seconds * H.init.tickRate
end

-- One pass over the view per window, on first use: things by handle and by the lists scripts ask for most.
local function index()
  local ix = H.index
  if ix then return ix end
  local view = H.view
  local team = view.team
  ix = { by_id = {}, enemy = {}, ally = {}, neutral = {}, shots = {}, pickups = {} }
  local by_id = ix.by_id
  local entities = view.entities
  for i = 1, #entities do
    local e = entities[i]
    by_id[e.id] = e
    local kind = e.kind
    if kind == "projectile" then
      ix.shots[#ix.shots + 1] = e
    elseif kind == "pickup" then
      ix.pickups[#ix.pickups + 1] = e
    elseif e.team == team then
      ix.ally[#ix.ally + 1] = e
    elseif e.team == "N" then
      ix.neutral[#ix.neutral + 1] = e
    else
      ix.enemy[#ix.enemy + 1] = e
    end
  end
  local structures = view.structures
  for i = 1, #structures do by_id[structures[i].id] = structures[i] end
  H.index = ix
  return ix
end

local function of_kind(list, kind)
  if kind == nil then return list end
  local out = {}
  for i = 1, #list do
    if list[i].kind == kind then out[#out + 1] = list[i] end
  end
  return out
end

--- cyberlane.unit(handle) -> entity or structure or nil
--- The unit, shot, pickup or structure with this handle, if it is in the view right now.
function cl.unit(handle)
  return index().by_id[handle]
end

--- cyberlane.enemies([kind]) -> list
--- Enemy units your team sees. `kind` narrows it to "operative" or "drone".
function cl.enemies(kind)
  return of_kind(index().enemy, kind)
end

--- cyberlane.allies([kind]) -> list
--- Units of your team, your own Operative included. `kind` narrows it to "operative" or "drone".
function cl.allies(kind)
  return of_kind(index().ally, kind)
end

--- cyberlane.neutrals() -> list
--- Neutral units (camp members) your team sees.
function cl.neutrals()
  return index().neutral
end

--- cyberlane.projectiles([side]) -> list
--- Shots in flight your team sees. `side` is "enemy" or "ally"; without it, all of them.
function cl.projectiles(side)
  local shots = index().shots
  if side == nil then return shots end
  local team = H.view.team
  local out = {}
  for i = 1, #shots do
    if (shots[i].team == team) == (side == "ally") then out[#out + 1] = shots[i] end
  end
  return out
end

--- cyberlane.pickups() -> list
--- Pickups your team sees.
function cl.pickups()
  return index().pickups
end

--- cyberlane.zones([side]) -> list
--- Zones, telegraphs and traps your team sees. `side` is "enemy" or "ally"; without it, all of them.
function cl.zones(side)
  local zones = H.view.zones
  if side == nil then return zones end
  local team = H.view.team
  local out = {}
  for i = 1, #zones do
    if (zones[i].team == team) == (side == "ally") then out[#out + 1] = zones[i] end
  end
  return out
end

--- cyberlane.structures([side]) -> list
--- Structures of the map. `side` is "enemy" or "ally"; without it, all of them.
function cl.structures(side)
  local all = H.view.structures
  if side == nil then return all end
  local team = H.view.team
  local out = {}
  for i = 1, #all do
    if (all[i].team == team) == (side == "ally") then out[#out + 1] = all[i] end
  end
  return out
end

--- cyberlane.camps() -> list
--- The neutral camps of the map with what you see of them now: id, type, side, buff, x, y and `members`, the
--- neutral units in sight within 6 m of the camp's post. A camp out of sight has no members listed; whether
--- it is up is for the script to remember.
function cl.camps()
  local out = {}
  local neutrals = index().neutral
  local camps = H.init.map.camps
  for i = 1, #camps do
    local c = camps[i]
    local members = {}
    for k = 1, #neutrals do
      local n = neutrals[k]
      local dx, dy = n.x - c.x, n.y - c.y
      if not n.inert and n.subtype == c.type and dx * dx + dy * dy <= 36 then members[#members + 1] = n end
    end
    out[i] = { id = c.id, type = c.type, side = c.side, buff = c.buff, x = c.x, y = c.y, members = members }
  end
  return out
end

--- cyberlane.players([side]) -> list
--- The players of the match (view.players). `side` is "enemy" or "ally".
function cl.players(side)
  local all = H.view.players
  if side == nil then return all end
  local team = H.view.team
  local out = {}
  for i = 1, #all do
    if (all[i].team == team) == (side == "ally") then out[#out + 1] = all[i] end
  end
  return out
end

--- cyberlane.player(seat) -> player or nil
--- The player on a seat.
function cl.player(seat)
  return H.view.players[seat + 1]
end

--- cyberlane.score() -> table
--- The public state of the match: { time, winner, A = { kills, structuresLost }, B = { ... } }.
function cl.score()
  local view = H.view
  local out = { time = view.timeSeconds, winner = view.winner, A = { kills = 0, structuresLost = 0 }, B = { kills = 0, structuresLost = 0 } }
  for i = 1, #view.players do
    local p = view.players[i]
    out[p.team].kills = out[p.team].kills + p.kills
  end
  for i = 1, #view.structures do
    local s = view.structures[i]
    if s.status ~= "up" then out[s.team].structuresLost = out[s.team].structuresLost + 1 end
  end
  return out
end

--- cyberlane.build([seat]) -> build
--- A copy of a player's public build, yours without an argument: { augments = { id = level }, programs = {
--- definitions } }. The copy is yours to change and to hand to `price`, `quote` or `commit`.
function cl.build(seat)
  local view = H.view
  local p = view.players[(seat or view.seat) + 1]
  return p and H.copy(p.build) or nil
end

--- cyberlane.program(id [, seat]) -> definition or nil
--- The definition of a Program in a player's public build (yours without `seat`). Read-only.
function cl.program(id, seat)
  local view = H.view
  local p = view.players[(seat or view.seat) + 1]
  if not p then return nil end
  local programs = p.build.programs
  for i = 1, #programs do
    if programs[i].id == id then return programs[i] end
  end
  return nil
end

--- cyberlane.program_state(id) -> state or nil
--- Charges and recast state of one of your Programs: id, charges, maxCharges, fill, stage, stageTicksLeft, on.
function cl.program_state(id)
  local programs = H.view.self.programs
  for i = 1, #programs do
    if programs[i].id == id then return programs[i] end
  end
  return nil
end

--- cyberlane.can_shop() -> boolean
--- True if a purchase would be accepted now: in your base, or while dead.
function cl.can_shop()
  return H.view.self.canShop
end

--- cyberlane.control() -> table
--- How the host treats your commands right now: `level`, `paused`, `domains` (which domains the level permits),
--- `switches` (movement, attack, programs, shop: true or false), `hand` (per domain the tick until which a hand's
--- input has priority, 0 if none) and `handPrograms` (per Program id the tick until which a manual cast or cancel
--- of that slot has priority).
function cl.control()
  return H.control
end

--- cyberlane.copy(value) -> value
--- A deep copy. Use it before changing anything that came out of the view.
function cl.copy(value)
  return H.copy(value)
end

--- cyberlane.log(...)
--- Writes a line to the script log of your client, like `print`. At most 200 lines per window.
function cl.log(...)
  H.log(...)
end

-- ---- prices ------------------------------------------------------------------------------------------------------

local function ask(op, value)
  return H.host_call(op, H.to_json(value))
end

--- cyberlane.price(build) -> credits or nil, reason, errors
--- P(E) of a proposed build, computed at once with the public price function (the same preview a player sees
--- in the shop). The cost of buying it is max(0, price - view.self.buildPrice). An illegal build gives nil, the
--- reason and the list of validation messages. A preview knows nothing about reservations of a running match;
--- the binding figure is the answer to `quote`.
function cl.price(build)
  local reply = H.unpack_packet(ask("price", build))
  if reply.price then return reply.price end
  return nil, reply.reason, reply.errors
end

--- cyberlane.explain(build) -> breakdown or nil, reason, errors
--- The breakdown of P(E) for a proposed build: total, one entry per Program (credits, uses per minute, lines
--- by block and term) and the build-level lines.
function cl.explain(build)
  local reply = H.unpack_packet(ask("explain", build))
  if reply.breakdown then return reply.breakdown end
  return nil, reply.reason, reply.errors
end

--- cyberlane.validate(program) -> true or false, errors
--- Checks one Program definition against the rules of the block vocabulary.
function cl.validate(program)
  local reply = H.unpack_packet(ask("validate", program))
  if reply.ok then return true end
  return false, reply.errors
end

--- cyberlane.catalogue([build]) -> table
--- The shop catalogue for a build (yours without an argument): all 23 body stats with step up/down, every
--- equipped Program with all valid parameter, scaling, block addition/removal and Program removal steps, and
--- all addable starters and attack passives. Each step carries its stable `id`, `cost`, `refund`, `before`
--- and `after`; call `cyberlane.step(build, id)` to obtain the validated resulting build.
function cl.catalogue(build)
  local target = build or cl.build()
  local reply = H.unpack_packet(ask("catalogue", target))
  return reply.catalogue
end

--- cyberlane.step(build, step_id) -> step or nil
--- Validates and prices one catalogue step by its stable id against `build`, returning the step with its
--- validated `build`, `cost`, `refund`, `before`, `after` (and `resolvedBefore`/`resolvedAfter` for amounts),
--- or nil if the step is not valid for `build`.
function cl.step(build, step_id)
  if type(build) ~= "table" then error("cyberlane.step: the build must be a table { augments, programs }", 2) end
  if type(step_id) ~= "string" then error("cyberlane.step: step_id must be a text", 2) end
  local reply = H.unpack_packet(ask("step", { build = build, id = step_id }))
  return reply.step
end

--- cyberlane.describe_amount(amount [, build]) -> breakdown
--- Resolves a Program amount (a number or scaling table) against `build`'s standing stats (yours without
--- `build`), returning `{ flat, terms, total, text }` (for example `"20 + 50% Weapon power = 45"`).
function cl.describe_amount(amount, build)
  local target = build or cl.build()
  local augments = type(target) == "table" and target.augments or {}
  local reply = H.unpack_packet(ask("describeAmount", { amount = amount, augments = augments }))
  return reply.breakdown
end

-- ---- acting ------------------------------------------------------------------------------------------------------

local DOMAIN = {
  move = "movement", stop = "movement", attackMove = "movement",
  attack = "attack",
  cast = "programs", cancel = "programs",
  quote = "shop", commit = "shop",
  ping = "comms", say = "comms",
}

-- Tells a script at once what the host would do with a command. The host decides again when the window ends;
-- this check is a convenience, not the rule.
local function allowed(kind, program)
  local c = H.control
  local domain = DOMAIN[kind]
  if c.paused then return false, "paused" end
  if not c.domains[domain] then return false, "level" end
  if c.switches[domain] == false then return false, "switch" end
  local view = H.view
  local until_tick = c.hand[domain]
  if domain == "programs" then
    if kind == "cancel" then program = view and view.self.casting and view.self.casting.program end
    until_tick = program and c.handPrograms[program]
  end
  if view and until_tick and until_tick > view.tick then return false, "hand" end
  return true
end

local function push(cmd)
  local ok, reason = allowed(cmd.type, cmd.program)
  if not ok then return false, reason end
  local q = H.queue
  q[#q + 1] = cmd
  return true
end

local function number(v, name, fn)
  if type(v) ~= "number" or v ~= v or v == math.huge or v == -math.huge then
    error("cyberlane." .. fn .. ": " .. name .. " must be a number, got " .. tostring(v), 3)
  end
  return v
end

local function handle(v, fn)
  if type(v) == "table" then v = v.id end
  if type(v) ~= "number" then error("cyberlane." .. fn .. ": the target must be a unit from the view or its handle", 3) end
  return v
end

local function program_id(v, fn)
  if type(v) == "table" then v = v.id end
  if type(v) ~= "string" then error("cyberlane." .. fn .. ": the Program must be an id or a definition", 3) end
  return v
end

--- cyberlane.move(x, y) -> ok, reason
--- Walk to a point. Movement.
function cl.move(x, y)
  return push({ type = "move", x = number(x, "x", "move"), y = number(y, "y", "move") })
end

--- cyberlane.stop() -> ok, reason
--- Drop the standing order and stand still. Movement.
function cl.stop()
  return push({ type = "stop" })
end

--- cyberlane.attack(target) -> ok, reason
--- Attack a unit or structure: close in and keep attacking until it is no legal target any more. Attack.
function cl.attack(target)
  return push({ type = "attack", target = handle(target, "attack") })
end

--- cyberlane.deny(target) -> ok, reason
--- Attack one of your own team's Drones (the attack a hand makes with the modifier key held). Attack.
function cl.deny(target)
  return push({ type = "attack", target = handle(target, "deny"), allowOwn = true })
end

--- cyberlane.attack_move(x, y [, target]) -> ok, reason
--- Walk to a point and attack the enemies that come into range on the way; with `target`, attack that unit
--- first. Movement.
function cl.attack_move(x, y, target)
  local cmd = { type = "attackMove", x = number(x, "x", "attack_move"), y = number(y, "y", "attack_move") }
  if target ~= nil then cmd.target = handle(target, "attack_move") end
  return push(cmd)
end

--- cyberlane.cast(program) -> ok, reason
--- Cast a Program that needs no aim (an area around you, a shield, a toggle, a channel). Programs.
function cl.cast(program)
  return push({ type = "cast", program = program_id(program, "cast") })
end

--- cyberlane.cast_target(program, target) -> ok, reason
--- Cast a Program on a unit. Programs.
function cl.cast_target(program, target)
  return push({ type = "cast", program = program_id(program, "cast_target"), target = handle(target, "cast_target") })
end

--- cyberlane.cast_point(program, x, y) -> ok, reason
--- Cast a Program at a point: the aim of a skillshot, the centre of a circle, the direction of a dash. Programs.
function cl.cast_point(program, x, y)
  return push({ type = "cast", program = program_id(program, "cast_point"), x = number(x, "x", "cast_point"), y = number(y, "y", "cast_point") })
end

--- cyberlane.cast_direction(program, dx, dy) -> ok, reason
--- Cast a Program in a direction. The rules core aims at a point, so this aims at the point 10 m from you in
--- that direction. Programs.
function cl.cast_direction(program, dx, dy)
  number(dx, "dx", "cast_direction")
  number(dy, "dy", "cast_direction")
  local len = sqrt(dx * dx + dy * dy)
  if len < 1e-9 then error("cyberlane.cast_direction: the direction must not be zero", 2) end
  local me = H.view.self
  return push({ type = "cast", program = program_id(program, "cast_direction"), x = me.x + dx / len * 10, y = me.y + dy / len * 10 })
end

--- cyberlane.cancel() -> ok, reason
--- End your own channel. Programs.
function cl.cancel()
  return push({ type = "cancel" })
end

--- cyberlane.quote(build) -> ok, reason
--- Ask the rules core what a build would cost right now, reservations included. The answer is a private
--- `quote` event two windows later. One quote per window takes effect. Shop.
function cl.quote(build)
  if type(build) ~= "table" then error("cyberlane.quote: the build must be a table { augments, programs }", 2) end
  return push({ type = "quote", build = H.copy(build) })
end

--- cyberlane.commit(build [, quote]) -> ok, reason
--- Buy or sell to a build: one transaction for the whole build, all or nothing. Upgrading costs
--- max(0, P(new) - P(old)) Credits; downgrading refunds floor(sellRefund * (P(old) - P(new))) Credits.
--- With `quote` = { revision, cost [, refund] } the transaction is refused if your build revision, cost or
--- refund has changed since. Accepted only in your base or while dead; the answer is a `purchase` or a
--- `rejected` event. Shop.
function cl.commit(build, quote)
  if type(build) ~= "table" then error("cyberlane.commit: the build must be a table { augments, programs }", 2) end
  local cmd = { type = "commit", build = H.copy(build) }
  if quote ~= nil then
    if type(quote) ~= "table" then error("cyberlane.commit: the quote must be a table { revision, cost [, refund] }", 2) end
    cmd.quote = { revision = number(quote.revision, "quote.revision", "commit"), cost = number(quote.cost, "quote.cost", "commit") }
    if quote.refund ~= nil then cmd.quote.refund = number(quote.refund, "quote.refund", "commit") end
  end
  return push(cmd)
end

--- cyberlane.ping(x, y [, kind]) -> ok, reason
--- Mark a point of the map for your team. `kind` is a short word of your choice ("danger", "help", "push").
--- At most one ping per second. Communication.
function cl.ping(x, y, kind)
  local ok, reason = allowed("ping")
  if not ok then return false, reason end
  if kind ~= nil and type(kind) ~= "string" then error("cyberlane.ping: kind must be a text", 2) end
  local pings = H.pings
  pings[#pings + 1] = { x = number(x, "x", "ping"), y = number(y, "y", "ping"), kind = kind or "ping" }
  return true
end

--- cyberlane.say(text) -> ok, reason
--- Send a text to your team (at most 200 characters, at most one message per second). Communication.
function cl.say(text)
  local ok, reason = allowed("say")
  if not ok then return false, reason end
  if type(text) ~= "string" then error("cyberlane.say: the message must be a text", 2) end
  local says = H.says
  says[#says + 1] = text
  return true
end

--- cyberlane.send(command) -> ok, reason
--- Queue a command given as a table in the form the rules core reads, for example { type = "move", x = 10,
--- y = 20 }. The functions above are shorter; this is for commands that are newer than this API.
function cl.send(command)
  if type(command) ~= "table" or type(command.type) ~= "string" then error("cyberlane.send: a command is a table with a type", 2) end
  if DOMAIN[command.type] == nil then
    -- A command type this API does not know: the host decides what to do with it.
    local q = H.queue
    q[#q + 1] = H.copy(command)
    return true
  end
  return push(H.copy(command))
end

-- ---- drawing -----------------------------------------------------------------------------------------------------

local SCREEN = { top = true, center = true, bottom = true }
local TEXT_CHARS = 40
local u_offset, s_sub = utf8.offset, string.sub

local function finite(v)
  return type(v) == "number" and v == v and v ~= math.huge and v ~= -math.huge
end

-- A drawing is somewhere: a unit (its table or handle; the drawing follows it), a point { x, y }, or for a
-- text a place on the screen.
local function place(at, fn, what, screen)
  if screen and type(at) == "string" and SCREEN[at] then return { screen = at } end
  if type(at) == "number" then return { unit = at } end
  if type(at) == "table" then
    if type(at.id) == "number" then return { unit = at.id } end
    if finite(at.x) and finite(at.y) then return { x = at.x, y = at.y } end
  end
  error("cyberlane." .. fn .. ": " .. what .. " must be a unit, its handle or a point { x, y }" .. (screen and ', or "top", "center" or "bottom"' or ""), 3)
end

local function draw(shape, options, fn)
  if options ~= nil and type(options) ~= "table" then error("cyberlane." .. fn .. ": options must be a table { color, seconds, key }", 3) end
  if options then
    if options.seconds ~= nil and not finite(options.seconds) then error("cyberlane." .. fn .. ": seconds must be a number", 3) end
    shape.color, shape.seconds, shape.key = options.color, options.seconds, options.key
  end
  local draws = H.draws
  draws[#draws + 1] = shape
  return true
end

--- cyberlane.draw_text(text, at [, options]) -> ok
--- Shows a short text (40 characters) to you and nobody else: at "top", "center" or "bottom" of the screen, at a
--- point { x, y } of the map, or under a unit (it follows the unit). options: color (white, cyan, green, yellow,
--- orange, red, violet or "#rrggbb"), seconds (how long it stays, 0.1 to 10, default 0.5) and key (a drawing
--- with a key replaces your last drawing with the same key, so a script that draws every window keeps one).
--- Drawings never leave your client and never enter the match; at most 12 new ones a window and 32 at a time
--- (the oldest gives way). They are drawn under the game's own rings, telegraphs and health bars, and they are
--- gone when your script is paused or stops.
function cl.draw_text(text, at, options)
  if type(text) ~= "string" then error("cyberlane.draw_text: the text must be a text", 2) end
  -- Cut here already, so that a long text never weighs on the window's output.
  local cut = u_offset(text, TEXT_CHARS + 1)
  if cut then text = s_sub(text, 1, cut - 1) end
  return draw({ kind = "text", text = text, at = place(at, "draw_text", "at", true) }, options, "draw_text")
end

--- cyberlane.draw_ring(at, radius [, options]) -> ok
--- A ring on the ground around a unit (it follows the unit) or a point, `radius` metres (at most 30). Options as
--- for draw_text.
function cl.draw_ring(at, radius, options)
  if not finite(radius) then error("cyberlane.draw_ring: radius must be a number", 2) end
  return draw({ kind = "ring", at = place(at, "draw_ring", "at"), radius = radius }, options, "draw_ring")
end

--- cyberlane.draw_line(from, to [, options]) -> ok
--- A line on the ground from a unit or point to a unit or point, with an arrow head at `to`. Options as for
--- draw_text.
function cl.draw_line(from, to, options)
  return draw({ kind = "line", at = place(from, "draw_line", "from"), to = place(to, "draw_line", "to") }, options, "draw_line")
end

--- cyberlane.draw_marker(unit [, options]) -> ok
--- Brackets on the ground around a unit, to mark it as yours to watch. Options as for draw_text.
function cl.draw_marker(unit, options)
  return draw({ kind = "marker", at = { unit = handle(unit, "draw_marker") } }, options, "draw_marker")
end

--- cyberlane.draw_clear([key]) -> ok
--- Takes away your drawing with this key, or all your drawings.
function cl.draw_clear(key)
  if key ~= nil and type(key) ~= "string" then error("cyberlane.draw_clear: the key must be a text", 2) end
  local draws = H.draws
  draws[#draws + 1] = { kind = "clear", key = key }
  return true
end

return cl
