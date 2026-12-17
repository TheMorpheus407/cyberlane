-- The pilot: what the ten example bots have in common. A bot is a build, a style and a handful of tactics for
-- its Programs (its own main.lua and kit.lua); the pilot is the player around them. One window, top to bottom:
--
--   1. Remember: positions, the kill feed, who shot at me, when every attacker last fired.
--   2. Dead? Then shop, and wait.
--   3. Something coming that can be dodged and is worth dodging? Step out of it.
--   4. On the way home (low, or rich enough to shop)? Walk or channel the Uplink, buy, heal, come back.
--   5. Cast: the bot's tactics pick at most one Program for this window.
--   6. Neutral objectives: a pickup close by, the Relay, the Wrecker (common/objectives.lua).
--   7. Play the role: the lane (common/lane.lua) or the jungle (common/jungle.lua).
--
-- Everything is decided from the view of the window and from what the script remembers. This file is ordinary
-- script code: copy it, change it, or write your own from the helper library alone.
local cl = require("cyberlane")
local dodge = require("cyberlane.dodge")
local geo = require("cyberlane.geometry")
local lasthit = require("cyberlane.lasthit")
local orbwalk = require("cyberlane.orbwalk")
local retreat = require("cyberlane.retreat")
local shop = require("cyberlane.shop")
local track = require("cyberlane.track")
local home = require("common.home")
local orders = require("common.orders")
local jungle = require("common.jungle")
local lane = require("common.lane")
local objectives = require("common.objectives")
local tactics = require("common.tactics")

local pilot = {}

-- Augment orders a bot without one of its own draws from (the default bots' plans).
local DEFAULT_CYCLES = {
  { "weapon", "integrity", "weapon", "fireRate", "plating" },
  { "weapon", "weapon", "fireRate", "integrity", "plating" },
  { "integrity", "weapon", "plating", "weapon", "fireRate", "mobility" },
}

-- A style is what makes two bots with the same build play differently. A bot overrides what it cares about;
-- ranges ({ low, high }) are drawn once per match from the script's random stream.
local DEFAULT_STYLE = {
  retreat_at = { 0.25, 0.4 }, -- Integrity share below which it goes home when an enemy Operative is near
  return_at = 0.9, -- share at which it leaves the base again
  standoff = { 3, 5 }, -- metres it keeps behind its foremost Drone
  aggression = { 1.0, 1.3 }, -- above 1 it takes even fights
  shop_at = { 1200, 1800 }, -- Credits that make it walk home to shop
  shop_factor = 2.5, -- how much of the next purchase's price makes a shopping trip worthwhile
  deny = "auto", -- finishes its own low Drones: true, false, or "auto" (only where it is worth an attack)
  dodge = 40, -- points a hit must cost before it is dodged; false: never dodges
  dodge_cost = 1, -- and it must cost more than this many of the bot's own attacks deal: a step aside is an attack not made
  patience = true, -- keeps its attack for a last hit that is coming up instead of pushing with it
  kite = false, -- metres inside its attack range to step back to between shots at an enemy Operative; false: stand
  flee = true, -- on the way home it still casts what lands for certain on whoever is chasing; false: only its escape
  siege_seconds = 8, -- seconds of tower fire it wants to afford before it steps into a defended tower's range
}

--- pilot.words(text) -> set
--- The words of a text joined with "+", as a table { word = true }.
function pilot.words(text)
  local out = {}
  local word = ""
  for i = 1, #(text or "") do
    local c = string.sub(text, i, i)
    if c == "+" then
      out[word], word = true, ""
    else
      word = word .. c
    end
  end
  if word ~= "" then out[word] = true end
  return out
end

local function draw(value)
  if type(value) == "table" then return value[1] + math.random() * (value[2] - value[1]) end
  return value
end

--- pilot.order(name [, programs]) -> { opening, cycle } or nil
--- The purchase order a bot plays instead of the one written in its main.lua, if there is one: the order the
--- league hands over to try (init.params.build, with `opening` and `plans`), else the bot's entry for this
--- team size in common/orders.lua, which `npm run orders` writes for the prices in force. A step names a
--- Program by its id in `programs` (the bot's kit; "uplink" is common/uplink.lua) or carries its definition;
--- { replace = id, program = ..., at = credits } swaps a Program for another once build and purse together are
--- worth `at` Credits. The variant "handorder" ignores common/orders.lua: the bot as it was written.
function pilot.order(name, programs)
  local init = cl.init
  local params = init.params
  local source
  if type(params.build) == "table" and type(params.build.opening) == "table" then
    source = { opening = params.build.opening, cycle = params.build.plans and params.build.plans[1] }
  elseif not pilot.words(params.variant).handorder then
    local by_size = orders[tostring(init.teamSize)]
    source = by_size and by_size[name]
  end
  if not source then return nil end
  local by_id = {}
  for _, def in pairs(programs or {}) do
    if type(def) == "table" and def.id and def.root then by_id[def.id] = def end
  end
  local function resolve(program)
    if type(program) ~= "string" then return program end
    if by_id[program] then return by_id[program] end
    if program == "uplink" then
      local ok, uplink = pcall(require, "common.uplink")
      if ok then return uplink end
    end
    return nil
  end
  local opening = {}
  for _, step in ipairs(source.opening) do
    if step.augment then
      opening[#opening + 1] = { augment = step.augment }
    elseif step.replace then
      local definition, old, at = resolve(step.program), step.replace, step.at or 0
      if definition then
        opening[#opening + 1] = {
          replace = old,
          program = definition,
          when = function(view, build)
            return shop.has_program(build, old) and view.self.buildPrice + view.self.credits >= at
          end,
        }
      end
    elseif step.program then
      local definition = resolve(step.program)
      if definition then opening[#opening + 1] = { program = definition } end
    end
  end
  local cycle = source.cycle
  if type(cycle) ~= "table" or #cycle == 0 then cycle = nil end
  return { opening = opening, cycle = cycle }
end

--- pilot.fly(spec) -> callbacks
--- Builds a bot. spec: name, opening (shopping steps in order), cycle or cycles (Augment orders for afterwards),
--- kit (tactics for its Programs, see common/tactics.lua), style (overrides of the defaults above), and
--- optionally think(bot, view) for anything of its own, called before the tactics: return true if it used the
--- window's action; escape(bot, view), called instead of the kit's tactics while the bot is on its way home;
--- retreat_kit, the tactics for the way home if they differ from the kit (a bot that casts from `think`); and
--- programs, the bot's Program definitions by name, so that an order made for the prices in force
--- (pilot.order) can replace `opening` and `cycle`.
function pilot.fly(spec)
  local order = pilot.order(spec.name, spec.programs)
  if order then
    -- The order replaces what the bot buys and nothing else: its kit, its style and its own thinking stay.
    local over = { opening = order.opening }
    -- `false` hides the bot's own cycles behind the order's one; without a cycle in the order they stay.
    if order.cycle then over.cycle, over.cycles = order.cycle, false end
    spec = setmetatable(over, { __index = spec })
  end
  -- Where every Operative holds an Uplink from the start, nobody buys one: the step is taken out of the order.
  local innate = retreat.innate_uplink()
  if innate and spec.opening then
    local kept = {}
    for _, step in ipairs(spec.opening) do
      if not (type(step.program) == "table" and step.program.id == innate and not step.replace) then kept[#kept + 1] = step end
    end
    spec = setmetatable({ opening = kept }, { __index = spec })
  end
  local bot = { spec = spec }

  local function on_start(init)
    local params = init.params
    local style = {}
    -- Drawn in the order of the names: `pairs` promises no order, and each draw moves the random stream on.
    for _, from in ipairs({ DEFAULT_STYLE, spec.style or {} }) do
      local names = {}
      for key in pairs(from) do names[#names + 1] = key end
      table.sort(names)
      for _, key in ipairs(names) do style[key] = draw(from[key]) end
    end
    -- A variant switches single habits off, to measure what each is worth: "nopatience", "nodeny", "nokite",
    -- "nododge", "noflee", "olddodge", "handorder", "lanes" (nobody plays the jungle), "noobjectives", "nobuffs",
    -- "norelay", "nowrecker" (neutral objectives it leaves alone), or several joined with "+" (params.variant; the
    -- league sets it from "lua:<package>:<variant>").
    local off = pilot.words(params.variant)
    if off.nopatience then style.patience = false end
    if off.nodeny then style.deny = false end
    if off.nokite then style.kite = false end
    if off.nododge then style.dodge = false end
    if off.nosure then style.sure = false end
    if off.noflee then style.flee = false end
    -- A deny takes the enemy's reward for one Drone down to the deny share, and it costs one attack that does
    -- not push the wave. Whether that is a good trade follows from published numbers: it is where Credits are
    -- scarce (the denied Credits are worth several seconds of everybody's passive income) and it is not in
    -- the short modes, where income is high and the push decides.
    if style.deny == "auto" then
      local credits = init.balance.credits
      local denied = (1 - credits.denyShare) * init.balance.drones.types.melee.lastHitCredits
      style.deny = denied >= 4 * credits.passivePerSecond
    end
    local cycles = spec.cycles or (spec.cycle and { spec.cycle }) or DEFAULT_CYCLES
    bot.init = init
    bot.style = style
    -- The jungle role needs a map with camps; the variant "lanes" keeps every seat on its lane.
    bot.role = params.role == "jungle" and #init.map.camps > 0 and not off.lanes and "jungle" or "lane"
    bot.tracker = track.new(init)
    bot.forecast = lasthit.new(init)
    bot.walker = orbwalk.new(init)
    -- "olddodge": the dodger as it was before it read which classes a threat touches (balance round 2).
    -- "zs<n>" sets the share of its Integrity that leaving a zone must save to n hundredths (zs0: leaves every
    -- zone worth `dodge` points; zs100: only one that would kill), to measure what leaving is worth.
    local zone_share = style.zone_share
    for word in pairs(off) do
      if string.sub(word, 1, 2) == "zs" and tonumber(string.sub(word, 3)) then zone_share = tonumber(string.sub(word, 3)) / 100 end
    end
    -- "dc<n>" sets what a step aside costs to n hundredths of one of its own basic attacks (style.dodge_cost;
    -- dc0: any hit worth `dodge` points is dodged, as before balance round 2, when a stream of small shots
    -- kept the bots from attacking: docs/balance/round-02.md).
    local dodge_cost = style.dodge_cost
    for word in pairs(off) do
      if string.sub(word, 1, 2) == "dc" and tonumber(string.sub(word, 3)) then dodge_cost = tonumber(string.sub(word, 3)) / 100 end
    end
    bot.dodger = style.dodge and dodge.new(init, { min_value = style.dodge, legacy = off.olddodge or nil, zone_share = zone_share, attack_cost = dodge_cost or nil }) or nil
    bot.planner = shop.new({ opening = spec.opening or {}, cycle = cycles[math.random(#cycles)] })
    bot.mode = "field"
    bot.sieging = false
    bot.cast_tick = -1000
    bot.lines = {}
    for _, l in ipairs(init.map.lanes) do bot.lines[l.id] = geo.lane(init.map, l.id, init.team) end
    bot.home_lane = bot.lines[params.lane] and params.lane or init.map.lanes[1].id
    bot.line = bot.lines[bot.home_lane]
    bot.spawn_x, bot.spawn_y = retreat.spawn(init)
    -- Sideways offset on the lane, mirrored for team B, so that bots of one lane do not stand on one spot.
    local side = (init.team == "A" and 1 or -1) * (init.slot % 2 == 0 and 1 or -1)
    bot.lateral = side * (1 + init.slot // 2) * 1.2
    bot.dangerous = lane.dangerous
    -- Which neutral objectives the bot plays. "noobjectives" leaves all of them alone; "nobuffs", "norelay" and
    -- "nowrecker" one each, to measure what each is worth.
    bot.objectives = not off.noobjectives and { buffs = not off.nobuffs, relay = not off.norelay, wrecker = not off.nowrecker } or false
    objectives.start(bot)
    jungle.start(bot)
  end

  -- One pass over the view: the lists every later step works with.
  local function read(view)
    local team = view.team
    local scene = { ally_drones = {}, enemy_drones = {}, ally_ops = {}, enemy_ops = {}, neutrals = {}, enemy_towers = {}, own_towers = {} }
    local me_id = view.self.id
    for _, e in ipairs(view.entities) do
      local kind = e.kind
      if kind == "drone" then
        local list = e.team == team and scene.ally_drones or scene.enemy_drones
        list[#list + 1] = e
      elseif kind == "operative" then
        if e.id ~= me_id then
          local list = e.team == team and scene.ally_ops or scene.enemy_ops
          list[#list + 1] = e
        end
      elseif kind == "neutral" and not e.inert then
        scene.neutrals[#scene.neutrals + 1] = e
      end
    end
    for _, s in ipairs(view.structures) do
      if s.status == "up" then
        local list = s.team == team and scene.own_towers or scene.enemy_towers
        list[#list + 1] = s
      end
    end
    scene.enemies_alive = bot.tracker:enemies_alive(view)
    return scene
  end

  local function on_window(view)
    if view.winner then return end
    bot.tracker:update(view)
    bot.forecast:update(view)
    local me = view.self
    bot.view, bot.me = view, me
    bot.cast_sent = false
    -- A purchase the rules core refuses is a mistake in the build order: say so in the log, a few times.
    for _, ev in ipairs(view.events) do
      if ev.type == "rejected" and ev.command == "commit" and ev.reason ~= "priceChanged" and ev.reason ~= "staleQuote" and (bot.complaints or 0) < 5 then
        bot.complaints = (bot.complaints or 0) + 1
        cl.log(spec.name .. ": purchase refused: " .. ev.reason .. (ev.errors and ev.errors[1] and (" (" .. ev.errors[1] .. ")") or ""))
      end
    end

    if not me.alive then
      bot.mode = "field"
      bot.doing = "dead"
      bot.planner:buy(view)
      return
    end

    bot.scene = read(view)

    -- Dodging comes first: it takes the feet for as long as it needs them. The bot may still shop.
    if bot.dodger then
      local x, y = bot.dodger:react(view)
      if x then
        if me.canShop then bot.planner:buy(view) end
        bot.walker.last_key = ""
        bot.doing = "dodge"
        cl.move(x, y)
        return
      end
    end

    if home.step(bot, view) then return end

    -- A channel of its own choosing (the Uplink is home.lua's): any order would end it, so it gets none.
    if me.casting and me.casting.kind == "channel" then
      bot.doing = "channel"
      return
    end

    -- At most one cast per window; it takes the place of the window's attack.
    if view.tick - bot.cast_tick >= 2 * bot.init.windowTicks and not me.disabled and not me.casting then
      local used = (spec.think and spec.think(bot, view)) or tactics.cast(bot, view, spec.kit or {})
      if used then
        bot.cast_tick = view.tick
        bot.cast_sent = true
      end
    end

    -- Neutral objectives come before the role: a pickup close by, the Relay, the Wrecker (common/objectives.lua).
    -- The variant "noobjectives" leaves them alone, to measure what they are worth.
    if bot.objectives and objectives.step(bot, view) then return end

    if bot.role == "jungle" and jungle.step(bot, view) then
      bot.doing = "jungle"
      return
    end
    lane.step(bot, view)
  end

  --- bot:attack(target [, where [, deny]])
  --- Orbwalks against a target: the attack when it is ready, the walk to `where` (default: stay) in between.
  --- In a window in which a cast went out, only the walk.
  function bot:attack(target, where, deny)
    local view = self.view
    -- A place to walk to between the shots is only good if the target can be shot from it.
    if where and geo.dist(where.x, where.y, target.x, target.y) - target.radius > self.me.attackRange - 0.2 then
      local x, y = orbwalk.stand_point(self.me, target)
      where = { x = x, y = y }
    end
    -- While something is coming, no order may lead back into it: not the walk, and not the attack, which
    -- makes the Operative stand.
    local dodger = self.dodger
    local danger = dodger and #dodger.serious > 0
    if where and danger and dodger:blocks(view, where.x, where.y) then where = nil end
    if self.cast_sent or (danger and dodger:blocks_stop(view)) then
      if where then self.walker:move(view, where.x, where.y) end
      return
    end
    -- An attack on a target out of range is an order to walk, and no check above has seen that walk. If the
    -- place the attack would be made from lies in what is coming, the bot does not go after the target; it
    -- attacks what it reaches from where it may stand. (Without this it left a zone, was sent after its target,
    -- walked back in and left again. The old dodger kept this quiet by finding no way out of a zone at all.)
    local hold = nil
    if danger and not dodger.options.legacy and geo.dist(self.me.x, self.me.y, target.x, target.y) - target.radius > self.me.attackRange then
      local sx, sy = orbwalk.stand_point(self.me, target)
      if dodger:blocks(view, sx, sy) then hold = true end
    end
    self.walker:step(view, target, { move = where, deny = deny, hold = hold })
  end

  --- bot:walk(x, y)
  --- Walks to a point, unless that would lead into something the dodger sees coming.
  function bot:walk(x, y)
    local view = self.view
    local dodger = self.dodger
    if dodger and #dodger.serious > 0 and dodger:blocks(view, x, y) then return end
    self.walker:move(view, x, y)
  end

  -- The variant "trace" prints, once a game minute, how the bot's windows so far were spent (bot.doing): the
  -- quickest way to see what a script does with its time against a given opponent.
  if pilot.words(cl.init.params.variant).trace then
    local spent, total = {}, 0
    local function traced(view)
      on_window(view)
      if view.winner then return end
      local what = bot.doing or "?"
      spent[what] = (spent[what] or 0) + 1
      total = total + 1
      if total % (600 // bot.init.windowTicks * 3) == 0 then
        local names = {}
        for name in pairs(spent) do names[#names + 1] = name end
        table.sort(names, function(a, b)
          if spent[a] ~= spent[b] then return spent[a] > spent[b] end
          return a < b
        end)
        local parts = {}
        for i = 1, math.min(#names, 9) do parts[#parts + 1] = string.format("%s %.0f%%", names[i], 100 * spent[names[i]] / total) end
        cl.log(string.format("trace %s at %d s: %s", spec.name, view.tick // bot.init.tickRate, table.concat(parts, ", ")))
      end
    end
    return { on_start = on_start, on_window = traced, bot = bot }
  end
  return { on_start = on_start, on_window = on_window, bot = bot }
end

return pilot
