-- The generic tactic: plays any legal build from what its Program definitions say.
--
-- A hand-written bot knows its three Programs by name. This module knows none: it reads every Program of the
-- build (what a cast must name, shape and reach of its hostile part, damage, control, protection, movement,
-- costs) and decides from that, the way a scripter would who was handed a build and told to win with it:
--
--   1. stay alive   heal and shield when hurt or when a tower turns on it; a dash out of what walking cannot dodge
--   2. finish       executes and conditional damage on a target that is low enough
--   3. combine      control first, then everything dodgeable while the target is held, then the rest; a second
--                   control only when the first is about to end
--   4. poke         casts on a unit always; a skillshot only from the distance at which its target cannot step
--                   out any more, or at a target that stands held, or while its last shots have been landing
--   5. commit       gap closers and pulls into a fight it expects to win; attack buffs while attacking
--   6. farm, siege  areas and piercing shots on Drone waves and camps, structure damage on structures
--
-- Last hits, denies, dodging, the walk home and the shopping are the pilot's (common/pilot.lua). This file is
-- the league's stand-in for "a good script for this build": the search for price errors finds its candidates
-- with a fast TypeScript tactic, and what it finds counts only if it holds when this module plays it against
-- the example bots (docs/balance/round-01.md).
local cl = require("cyberlane")
local dodge = require("cyberlane.dodge")
local geo = require("cyberlane.geometry")

local G = {}

-- Integrity of the target a percentage is read against when damage is estimated.
local REF_TARGET = 800
local EMPTY = {}

local SHAPES = {
  ["del.target_enemy"] = "target", ["del.line"] = "line", ["del.line_area"] = "lineArea", ["del.cone"] = "cone",
  ["del.circle"] = "circle", ["del.nova"] = "nova", ["del.attack"] = "attack", ["del.global"] = "global",
  ["wld.trap"] = "trap",
}
-- What a hostile effect inside del.self is: a drawback the owner accepts, and no reason to cast.
local HOSTILE = {
  ["dmg.direct"] = true, ["dmg.dot"] = true, ["dmg.execute"] = true, ["dmg.echo"] = true,
  ["cc.slow"] = true, ["cc.stun"] = true, ["cc.root"] = true, ["cc.airborne"] = true, ["cc.silence"] = true,
  ["cc.knockback"] = true, ["cc.pull"] = true, ["cc.taunt"] = true, ["cc.fear"] = true, ["cc.charm"] = true,
  ["cc.blind"] = true, ["cc.disarm"] = true, ["cc.sleep"] = true, ["cc.suppress"] = true, ["cc.ground"] = true,
  ["cc.tether"] = true, ["cc.polymorph"] = true, ["cc.break"] = true, ["cc.banish"] = true,
  ["st.debuff"] = true, ["st.vulnerable"] = true, ["st.heal_reduction"] = true, ["st.steal"] = true,
  ["vis.reveal"] = true, ["mob.swap"] = true,
}
local RANK = { none = 0, point = 1, ally = 2, enemy = 3 }

local function amount_of(a, s)
  if type(a) == "number" then return a end
  if type(a) ~= "table" then return 0 end
  return (a.flat or 0) + (a.weaponPower or 0) * s.weaponPower + (a.compute or 0) * s.compute
    + (a.maxIntegrity or 0) * s.maxIntegrity + (a.perStack or 0) * 2 + (a.perMetre or 0) * 8
end

local function children(node, slot)
  local kids = node[slot]
  if type(kids) ~= "table" then return EMPTY end
  if kids.block then return { kids } end
  return kids
end

local function has(list, value)
  for i = 1, #list do
    if list[i] == value then return true end
  end
  return false
end

--- generic.analyse(definition, stats) -> play
--- What one Program is for, in the terms the tactic decides by. `stats` are the owner's weaponPower, compute
--- and maxIntegrity. Fields: id, kind, aim ("none", "enemy", "ally", "point"), castRange, castClasses, windup,
--- channel, bandwidth, energy, integrity, credits, maxCharges, shape ("none", "target", "line", "lineArea",
--- "cone", "circle", "nova", "attack", "global", "trap"), reach, radius, width, speed, delay, affects, multi,
--- damage (to one unit per use), waveDamage (to one unit that never leaves), stun, root, slow, push, pull, rider,
--- needsLow, heal, shield, attackBuff, statBuff, haste, ally, move ("none", "aim", "target", "away"),
--- moveDistance, blink, teleport, hostile.
function G.analyse(def, stats)
  local root = def.root
  local kind = string.sub(root.block, 5)
  local cost = root.cost or EMPTY
  local p = {
    id = def.id, kind = kind, aim = "none", castRange = 0, castClasses = {}, groundMobility = false,
    windup = kind == "channel" and 0 or (root.castTime or 0),
    channel = kind == "channel" and (root.seconds or 0) or 0,
    bandwidth = cost.bandwidth or 0, energy = cost.energy or 0, integrity = cost.integrity or 0, credits = cost.credits or 0,
    maxCharges = root.charges and (root.charges.max or 1) or 0,
    shape = "none", reach = 0, radius = 0, width = 0, speed = 0, delay = 0, angle = 0, affects = {}, multi = false,
    damage = 0, waveDamage = 0, stun = 0, root = 0, slow = 0, push = 0, pull = 0, rider = false, needsLow = 0,
    heal = 0, shield = 0, attackBuff = false, statBuff = false, haste = false, ally = false,
    move = "none", moveDistance = 0, blink = false, teleport = false, neutralControl = false, hostile = false,
  }
  -- What a cast has to name is the strongest need among the blocks that run with the aim of the cast.
  local function need(n, a)
    local targeted = a == "enemy" or a == "ally"
    if RANK[a] > RANK[p.aim] then
      p.aim = a
      if targeted then
        p.castRange = n.range or 0
        p.castClasses = {}
        for _, c in ipairs(n.affects or EMPTY) do p.castClasses[#p.castClasses + 1] = c end
      end
    elseif a == p.aim and targeted then
      p.castRange = math.min(p.castRange, n.range or 0)
      local both = {}
      for _, c in ipairs(p.castClasses) do
        if has(n.affects or EMPTY, c) then both[#both + 1] = c end
      end
      p.castClasses = both
    end
  end
  -- mul: how often the node runs per use on one unit that leaves when it can; wave: on one that never leaves.
  local walk
  walk = function(n, mul, wave, side, low, at_cast)
    local b = n.block
    local function kids(slot, m, w, s, l, c)
      for _, k in ipairs(children(n, slot)) do walk(k, m, w, s or side, l or low, c or false) end
    end
    local shape = SHAPES[b]
    if shape then
      local hostile_side = n.side ~= "ally"
      if at_cast then
        if b == "del.target_enemy" then
          need(n, "enemy")
        elseif b == "del.line" or b == "del.line_area" or b == "del.cone" or b == "del.circle" or b == "wld.trap" then
          need(n, "point")
        end
      end
      if hostile_side and p.shape == "none" and (at_cast or b == "del.nova" or b == "del.attack") then
        p.shape = shape
        p.affects = n.affects or { "operative" }
        if shape == "target" then
          p.reach = n.range
        elseif shape == "line" then
          p.reach, p.width, p.speed = n.range, n.width, n.speed
          if n.hit and n.hit.block ~= "hit.first" then p.multi = true end
        elseif shape == "lineArea" then
          p.reach, p.width, p.multi = n.range, n.width, true
        elseif shape == "cone" then
          p.reach, p.angle, p.multi = n.range, n.angle or 60, true
          p.width = n.range * p.angle / 90
        elseif shape == "circle" then
          p.reach, p.radius, p.delay, p.multi = n.range + n.radius, n.radius, n.delay or 0, true
        elseif shape == "nova" then
          p.reach, p.radius, p.multi = n.radius, n.radius, true
        elseif shape == "trap" then
          p.reach, p.radius = n.range or 5, n.radius
        elseif shape == "global" then
          p.reach, p.multi = 1000, true
        end
      end
      local s = hostile_side and "enemy" or "ally"
      if b == "del.attack" then
        kids("onHit", mul * (n.count or 1), wave * (n.count or 1), s)
        p.attackBuff = true
      elseif b == "del.line" then
        kids("onHit", mul, wave, s)
        kids("onEnd", mul * 0.5, wave * 0.5, s)
      elseif b == "del.circle" then
        kids("effects", mul, wave, s)
        kids("atPoint", mul, wave, s)
      elseif b == "wld.trap" then
        kids("onTrigger", mul * 0.3, wave * 0.3, s)
      else
        kids("effects", mul, wave, s)
      end
      return
    end
    if b == "act.active" then
      kids("do", mul, wave, nil, nil, true)
    elseif b == "act.channel" then
      kids("onStart", mul, wave, nil, nil, true)
      local ticks = math.max(1, math.floor((n.seconds or 1) / (n.interval or 1)))
      kids("onTick", mul * ticks, wave * ticks, nil, nil, true)
      kids("onComplete", mul, wave, nil, nil, true)
    elseif b == "act.toggle" then
      kids("while", mul, wave, nil, nil, true)
    elseif b == "act.passive" then
      kids("standing", mul, wave)
    elseif b == "del.self" then
      for _, k in ipairs(children(n, "effects")) do
        if not HOSTILE[k.block] then walk(k, mul, wave, "owner", low, false) end
      end
    elseif b == "del.target_ally" then
      if at_cast then need(n, "ally") end
      p.ally = true
      kids("effects", mul, wave, "ally")
    elseif b == "del.delay" then
      local times = n["repeat"] or 1
      kids("then", mul * times, wave * times, nil, nil, at_cast)
    elseif b == "wld.zone" then
      local hostile_side = n.side ~= "ally"
      if hostile_side and p.shape == "none" then
        p.shape = "nova"
        p.reach, p.radius = n.radius, n.radius
        p.affects = n.affects or { "operative", "drone", "neutral" }
      end
      if hostile_side then p.multi = true end
      local all = math.max(1, math.floor((n.seconds or 3) / (n.interval or 0.5)))
      -- A unit that walks out takes the first pulses only; a Drone takes them all.
      kids("effects", mul * math.min(3, all), wave * all, hostile_side and "enemy" or "ally")
    elseif b == "cnd.hp" then
      local below = (n.who == "target" and n.below) or low
      kids("then", mul, wave, nil, below, at_cast)
      kids("else", mul * 0.3, wave * 0.3, nil, low, at_cast)
    elseif b == "cnd.time_in_state" or b == "cnd.target_status" or b == "cnd.facing" or b == "cnd.isolation"
      or b == "cnd.line_of_sight" or b == "cnd.distance" or b == "cnd.terrain" then
      kids("then", mul * 0.5, wave * 0.5, nil, nil, at_cast)
      kids("else", mul * 0.5, wave * 0.5, nil, nil, at_cast)
    elseif b == "del.split" or b == "del.chain" then
      p.multi = true
      kids("effects", mul, wave, "enemy")
    elseif b == "stk.stack" then
      kids("onAdd", mul, wave)
      kids("onThreshold", mul / math.max(1, n.threshold or 1), wave / math.max(1, n.threshold or 1))
      kids("onConsume", mul, wave)
      if side == "enemy" then p.rider = true end
    elseif b == "dmg.direct" then
      if side == "enemy" then
        local base = amount_of(n.amount, stats)
        local pct = (n.pctOf and n.pctOf ~= "none") and (n.pct or 0) * REF_TARGET * (n.pctOf == "max" and 1 or 0.5) or 0
        p.damage = p.damage + (base + pct) * mul
        p.waveDamage = p.waveDamage + (base + math.min(pct, n.pctCap or 300)) * wave
        if low > 0 and base + pct > 0 then p.needsLow = math.max(p.needsLow, low) end
      end
    elseif b == "dmg.dot" then
      if side == "enemy" then
        local per = amount_of(n.amount, stats) + ((n.pctOf and n.pctOf ~= "none") and (n.pct or 0) * REF_TARGET * 0.6 or 0)
        p.damage = p.damage + per * math.min(n.seconds or 0, 4) * math.min(mul, 1.5)
        p.waveDamage = p.waveDamage + amount_of(n.amount, stats) * (n.seconds or 0) * math.min(wave, 1.5)
      end
    elseif b == "dmg.execute" then
      if side == "enemy" then
        p.needsLow = math.max(p.needsLow, n.threshold or 0)
        p.damage = p.damage + (n.threshold or 0) * REF_TARGET * mul
      end
    elseif b == "dmg.echo" then
      if side == "enemy" then
        p.damage = p.damage + ((n.flat or 0) + (n.pct or 0.3) * 180) * mul
        p.rider = true
      end
    elseif b == "cc.stun" or b == "cc.airborne" or b == "cc.taunt" or b == "cc.fear" or b == "cc.charm"
      or b == "cc.sleep" or b == "cc.suppress" or b == "cc.polymorph" or b == "cc.banish" or b == "cc.forced_attack" then
      if side == "enemy" then p.stun = math.max(p.stun, n.seconds or 0) end
    elseif b == "cc.time_stop" then
      if at_cast then need(n, "point") end
      if p.shape == "none" then
        p.shape = "circle"
        p.reach = (n.range or 8) + (n.radius or 3.5)
        p.radius = n.radius or 3.5
        p.affects = { "operative" }
        p.multi = true
      end
      p.stun = math.max(p.stun, n.seconds or 2.5)
    elseif b == "cc.root" then
      if side == "enemy" then p.root = math.max(p.root, n.seconds or 0) end
    elseif b == "cc.slow" then
      if side == "enemy" then p.slow = math.max(p.slow, (n.pct or 0) * (n.seconds or 0)) end
    elseif b == "cc.knockback" then
      if side == "enemy" then p.push = math.max(p.push, n.distance or 0) end
    elseif b == "cc.pull" then
      if side == "enemy" then p.pull = math.max(p.pull, n.distance or 0) end
    elseif b == "mob.swap" then
      if side == "enemy" then p.pull = math.max(p.pull, 4) end
    elseif b == "st.debuff" or b == "st.vulnerable" or b == "cc.silence" or b == "cc.blind" or b == "cc.disarm"
      or b == "cc.ground" or b == "cc.break" or b == "cc.tether" or b == "st.heal_reduction" or b == "st.steal"
      or b == "vis.reveal" or b == "frm.copy" then
      if side == "enemy" then p.rider = true end
    elseif b == "msc.neutral_interaction" then
      p.neutralControl = true
      if side == "enemy" then p.rider = true end
    elseif b == "def.heal" then
      p.heal = p.heal + amount_of(n.amount, stats) * mul
    elseif b == "def.shield" then
      p.shield = p.shield + amount_of(n.amount, stats) * mul
    elseif b == "def.damage_reduction" or b == "def.invulnerable" or b == "def.stasis" or b == "def.untargetable"
      or b == "def.health_floor" or b == "def.spell_shield" or b == "def.cleanse" or b == "def.evasion"
      or b == "def.projectile_block" or b == "def.revive" or b == "def.rewind" then
      if b == "def.projectile_block" and at_cast then need(n, "point") end
      if side ~= "enemy" then p.shield = p.shield + 150 * mul end
    elseif b == "def.lifesteal" then
      p.attackBuff = true
    elseif b == "st.buff" then
      if n.stat == "weaponPower" or n.stat == "fireRate" then p.attackBuff = true else p.statBuff = true end
    elseif b == "frm.stance" then
      if n.gainStat == "weaponPower" or n.gainStat == "fireRate" then p.attackBuff = true else p.statBuff = true end
    elseif b == "st.boost" or b == "cd.reduce" or b == "cd.reset" or b == "vis.true_sight" or b == "vis.disguise"
      or b == "vis.remote_view" or b == "wld.sensor" or b == "wld.pet" or b == "wld.clone" or b == "wld.decoy"
      or b == "wld.smoke" or b == "wld.pickup" or b == "ter.brush" or b == "mob.portal" then
      if at_cast and (b == "vis.remote_view" or b == "wld.decoy" or b == "wld.smoke" or b == "wld.pickup" or b == "ter.brush" or b == "mob.portal") then
        need(n, "point")
      end
      p.statBuff = true
    elseif b == "wld.turret" then
      if at_cast then need(n, "point") end
      if p.shape == "none" then
        p.shape = "circle"
        p.reach = (n.range or 6) + (n.attackRange or 7)
        p.radius = n.attackRange or 7
        p.affects = { "operative", "drone" }
        p.multi = true
      end
      p.damage = p.damage + amount_of(n.amount or 25, stats) * 3 * mul
    elseif (b == "wld.wall" or b == "wld.enclosure") and n.stopsMove == "none" then
      -- Stops projectiles only: a screen to retreat behind, used like a shield (cast towards the own base).
      if at_cast then need(n, "point") end
      if side ~= "enemy" then p.shield = p.shield + 150 * mul end
    elseif b == "wld.wall" or b == "wld.enclosure" then
      if at_cast then need(n, "point") end
      if p.shape == "none" then
        p.shape = "circle"
        local rad = b == "wld.enclosure" and (n.radius or 4) or (n.width or 4) * 0.5
        p.reach = (n.range or 8) + rad
        p.radius = rad
        p.affects = { "operative" }
        p.multi = true
      end
      p.root = math.max(p.root, 1)
      p.rider = true
    elseif b == "mob.haste" or b == "vis.stealth" or b == "vis.camouflage" or b == "mob.terrain_pass" then
      p.haste = true
    elseif b == "mob.dash" then
      if at_cast then
        need(n, "point")
        p.groundMobility = true
      end
      p.move, p.moveDistance = n.toward or "aim", n.distance or 0
    elseif b == "mob.leap" then
      if at_cast then
        need(n, "point")
        p.groundMobility = true
      end
      p.move, p.moveDistance = "aim", n.distance or 0
    elseif b == "mob.grapple" then
      if at_cast then
        need(n, "point")
        p.groundMobility = true
      end
      p.move, p.moveDistance = "aim", n.range or 10
      kids("onHit", mul, wave, "enemy")
    elseif b == "mob.blink" then
      if at_cast then need(n, "point") end
      p.move, p.moveDistance, p.blink = "aim", n.distance or 0, true
    elseif b == "mob.return" then
      p.move, p.moveDistance, p.blink = "aim", 6, true
    elseif b == "mob.teleport" then
      p.teleport = true
    end
  end
  walk(root, 1, 1, "owner", 0, false)
  if root.trigger then
    -- A Daemon: what its trigger sets off counts, but nothing of it is ever cast.
    for _, k in ipairs(children(root.trigger, "effects")) do walk(k, 1, 1, "enemy", 0, false) end
  end
  p.hostile = p.damage > 0 or p.stun > 0 or p.root > 0 or p.slow > 0 or p.push > 0 or p.pull > 0 or p.rider
  return p
end

--- generic.style(opening) -> style
--- How a build wants to be played, as overrides of the pilot's style. One case is told apart: a build with two
--- or more Programs that protect its owner (a shield, a heal) is a front line. It can afford a tower's fire, so
--- it steps into range earlier, stands closer, retreats later and comes back sooner. Measured on the registered
--- shield-and-heal build against its hand-written script (docs/balance/round-01.md): 40 % of 320 matches with
--- the default style, 47 % of 320 with this one. The difference is small and at the edge of what 320 matches
--- can show; the style is kept because it is the hand-written script's, not because it is proven.
function G.style(opening)
  local protective = 0
  local stats = { weaponPower = 50, compute = 0, maxIntegrity = 600 }
  for _, step in ipairs(opening) do
    if step.program then
      local p = G.analyse(step.program, stats)
      if p.kind ~= "passive" and (p.heal > 0 or p.shield > 0) and not p.hostile then protective = protective + 1 end
    end
  end
  if protective >= 2 then
    return { retreat_at = { 0.2, 0.28 }, return_at = 0.8, siege_seconds = 5, standoff = { 2, 3 }, aggression = { 1.1, 1.3 } }
  end
  return {}
end

-- ---- state --------------------------------------------------------------------------------------------------

local function state_of(bot, view)
  local st = bot.generic
  if not st then
    st = { plays = {}, revision = -1, borrowed_sig = "", cast_at = {}, lock_id = -1, lock_until = 0, landed = {}, waiting = {} }
    bot.generic = st
  end
  local me = view.self
  local sig = ""
  for _, ps in ipairs(me.programs) do
    if ps.borrowed then sig = sig .. ps.id .. ":" .. (ps.borrowed.name or "") .. ";" end
  end
  if st.revision ~= me.revision or st.borrowed_sig ~= sig then
    st.revision = me.revision
    st.borrowed_sig = sig
    st.plays = {}
    local stats = { weaponPower = me.attackDamage, compute = me.compute, maxIntegrity = me.maxIntegrity }
    for _, def in ipairs(me.build.programs) do
      local active_def = def
      for _, ps in ipairs(me.programs) do
        if ps.id == def.id and ps.borrowed then
          active_def = ps.borrowed
          break
        end
      end
      st.plays[#st.plays + 1] = G.analyse(active_def, stats)
    end
  end
  return st
end

-- Reads from the window's events which dodgeable casts found an Operative, so that the next one knows whether
-- this opponent steps aside.
local function observe(bot, view, st)
  local me = view.self
  for _, ev in ipairs(view.events) do
    if ev.type == "damage" and ev.attacker == me.id and ev.program and st.waiting[ev.program] then
      local t = cl.unit(ev.target)
      if t and t.kind == "operative" then
        st.landed[ev.program] = (st.landed[ev.program] or 0.5) * 0.7 + 0.3
        st.waiting[ev.program] = nil
      end
    end
  end
  for id, tick in pairs(st.waiting) do
    if view.tick - tick > 2 * bot.init.tickRate then
      st.landed[id] = (st.landed[id] or 0.5) * 0.7
      st.waiting[id] = nil
    end
  end
end

local function program_state(me, id)
  for _, s in ipairs(me.programs) do
    if s.id == id then return s end
  end
  return nil
end

local function ready(bot, view, st, p)
  local me = view.self
  if p.kind == "passive" or p.teleport then return false end
  if p.bandwidth > me.bandwidth or p.energy > me.energy or p.integrity >= me.integrity or p.credits > me.credits then return false end
  if p.groundMobility and me.rooted then return false end
  if view.tick - (st.cast_at[p.id] or -1000) < 2 * bot.init.windowTicks then return false end
  local s = program_state(me, p.id)
  return s ~= nil and (s.charges >= 1 or s.stage > 0)
end

-- Share of the scarcer resource left after the cast; 1 if the Program costs nothing.
local function reserve_after(view, p)
  local me = view.self
  local r = 1
  if p.bandwidth > 0 then r = math.min(r, (me.bandwidth - p.bandwidth) / math.max(1, me.maxBandwidth)) end
  if p.energy > 0 then r = math.min(r, (me.energy - p.energy) / math.max(1, me.maxEnergy)) end
  if p.integrity > 0 then r = math.min(r, (me.integrity - p.integrity) / math.max(1, me.maxIntegrity) - 0.3) end
  if p.credits > 0 then r = math.min(r, 0.2) end
  return r
end

-- Ticks for which a unit is visibly held (stunned, knocked up or rooted).
local function held_ticks(e)
  local t = 0
  for _, f in ipairs(e.effects) do
    if (f.kind == "stun" or f.kind == "airborne" or f.kind == "root") and f.hostile then t = math.max(t, f.ticksLeft or 0) end
  end
  if t == 0 and (e.disabled or e.rooted) then t = 2 end
  return t
end

-- Distance inside which a travelling shot cannot be walked out of: the same sum the price function does.
local function sure_distance(bot, p, target)
  local speed = math.max(0.5, target.moveSpeed)
  local reaction = 2 * bot.init.windowTicks / bot.init.tickRate
  return math.max(0, p.speed * ((p.width / 2 + target.radius) / speed + reaction - p.windup))
end

-- True if the hostile part of `p` can touch `e` (a unit or structure of class `cls`) from where the bot stands.
local function reaches(view, p, e, cls)
  if not has(p.affects, cls) then return false end
  local me = view.self
  local edge = geo.dist(e.x, e.y, me.x, me.y) - e.radius
  if p.aim == "enemy" and (not has(p.castClasses, cls) or edge > p.castRange - 0.2) then return false end
  local shape = p.shape
  if shape == "target" then return p.aim == "enemy" end
  if shape == "line" then return edge <= p.reach * 0.92 end
  if shape == "lineArea" or shape == "cone" then return edge <= p.reach - 0.3 end
  if shape == "circle" then return edge <= p.reach - p.radius * 0.5 end
  if shape == "nova" then return edge <= p.radius * 0.85 end
  if shape == "trap" then return edge <= p.reach end
  if shape == "global" then return true end
  return false
end

-- Whether a cast now lands for certain on an Operative, short of a blink.
local function sure(bot, view, p, e, held)
  if p.shape == "target" or p.shape == "global" then return true end
  if held then return p.windup + p.delay <= 0.8 end
  if e.casting then return p.windup + p.delay <= (e.casting.ticksLeft or 0) / bot.init.tickRate + 0.2 end
  local me = view.self
  if p.shape == "line" then return geo.dist(e.x, e.y, me.x, me.y) <= sure_distance(bot, p, e) end
  local warning = p.windup + p.delay
  if p.shape == "circle" then
    -- A ground area led onto its target: the target has to carry its whole body out (the radius plus its own)
    -- and learns of the cast one reaction late. The same sum the price function does for an instant area.
    local reaction = 2 * bot.init.windowTicks / bot.init.tickRate
    return warning <= reaction + (p.radius + e.radius) / math.max(0.5, e.moveSpeed) - 0.1
  end
  if p.shape == "nova" or p.shape == "cone" or p.shape == "lineArea" then return warning <= 0.3 end
  return false
end

-- The cast of a hostile Program on an Operative: on the unit, or led to where it will be.
local function cast_at(bot, view, p, e)
  local me = view.self
  if p.aim == "enemy" then return cl.cast_target(p.id, e) end
  if p.aim == "none" then return cl.cast(p.id) end
  local window = bot.init.windowTicks / bot.init.tickRate
  if p.shape == "line" then
    local x, y = bot.tracker:aim(me, e, math.max(1, p.speed), p.windup + window)
    return cl.cast_point(p.id, x, y)
  end
  local x, y = bot.tracker:lead(e, p.windup + p.delay + window)
  return cl.cast_point(p.id, x, y)
end

local function cast_on_place(p, x, y, unit)
  if p.aim == "enemy" then return unit ~= nil and cl.cast_target(p.id, unit) end
  if p.aim == "none" then return cl.cast(p.id) end
  if p.aim == "point" then return cl.cast_point(p.id, x, y) end
  return false
end

local function self_cast(bot, p)
  if p.aim == "none" then return cl.cast(p.id) end
  if p.aim == "ally" then return cl.cast_target(p.id, bot.me) end
  if p.aim == "point" then return cl.cast_point(p.id, bot.spawn_x, bot.spawn_y) end
  return false
end

local function is_control(p)
  return p.stun > 0 or p.root > 0
end

local function by_distance(bot, list)
  local me = bot.me
  local out = {}
  for i = 1, #list do out[i] = list[i] end
  table.sort(out, function(a, b)
    local da, db = geo.dist2(a.x, a.y, me.x, me.y), geo.dist2(b.x, b.y, me.x, me.y)
    if da ~= db then return da < db end
    return a.id < b.id
  end)
  return out
end

-- Where to put an area or a piercing shot so that it touches most of a group of units: the aim point, the unit
-- there and the number touched. nil with fewer than `least`.
local function best_group(bot, p, units, least)
  local me = bot.me
  local near = {}
  local range = (p.shape == "circle" and (p.reach - p.radius) or p.reach) * 0.92
  for _, d in ipairs(units) do
    if geo.dist(d.x, d.y, me.x, me.y) <= (p.shape == "nova" and p.radius * 0.95 or range + (p.shape == "circle" and p.radius * 0.5 or 0)) then near[#near + 1] = d end
  end
  if #near < least then return nil end
  if p.shape == "nova" then return me.x, me.y, nil, #near end
  local best, best_n = nil, 0
  for _, d in ipairs(near) do
    local n = 0
    if p.shape == "circle" then
      if geo.dist(d.x, d.y, me.x, me.y) <= range then
        for _, o in ipairs(near) do
          if geo.dist(d.x, d.y, o.x, o.y) <= p.radius + o.radius - 0.1 then n = n + 1 end
        end
      end
    elseif p.shape == "cone" then
      local ux, uy = geo.normalize(d.x - me.x, d.y - me.y)
      for _, o in ipairs(near) do
        if geo.in_cone(o.x, o.y, me.x, me.y, ux, uy, p.reach, p.angle) then n = n + 1 end
      end
    else
      local ux, uy = geo.normalize(d.x - me.x, d.y - me.y)
      for _, o in ipairs(near) do
        if geo.in_strip(o.x, o.y, me.x, me.y, ux, uy, p.reach, p.width / 2 + o.radius) then n = n + 1 end
      end
    end
    if n > best_n or (n == best_n and best and d.id < best.id) then best, best_n = d, n end
  end
  if not best or best_n < least then return nil end
  return best.x, best.y, best, best_n
end

-- True if another Program of the build draws on the same pool as `p` for something that is cast at Operatives:
-- only then is there a reason to hold resources back from the wave.
local function shares_pool(st, p)
  for _, q in ipairs(st.plays) do
    if q ~= p and q.kind ~= "passive" and (q.hostile or q.heal > 0 or q.shield > 0 or q.move ~= "none") then
      if (p.bandwidth > 0 and q.bandwidth > 0) or (p.energy > 0 and q.energy > 0) then return true end
    end
  end
  return false
end

-- ---- the window's cast --------------------------------------------------------------------------------------

--- generic.cast(bot, view) -> boolean
--- The pilot's `think`: at most one cast for this window, chosen from the build's definitions. True if a cast
--- went out.
function G.cast(bot, view)
  local me = view.self
  local st = state_of(bot, view)
  observe(bot, view, st)
  if #st.plays == 0 then return false end
  local hz = bot.init.tickRate
  local window = bot.init.windowTicks
  local scene = bot.scene
  local share = me.integrity / me.maxIntegrity
  local foes = by_distance(bot, scene.enemy_ops)
  local nearest = foes[1]
  local nearest_d = nearest and geo.dist(nearest.x, nearest.y, me.x, me.y) or math.huge
  local under_fire = bot.tracker:hurt_within(1) or nearest_d <= 8
  local function done(p, ok)
    if ok then st.cast_at[p.id] = view.tick end
    return ok and true or false
  end

  -- Toggles are on for fights and off in between, to save their upkeep.
  for _, p in ipairs(st.plays) do
    if p.kind == "toggle" and p.aim == "none" and view.tick - (st.cast_at[p.id] or -1000) >= 4 * window then
      local s = program_state(me, p.id)
      local want = nearest_d <= 10
      if s and s.on ~= want and (not want or ready(bot, view, st, p)) then return done(p, cl.cast(p.id)) end
    end
  end
  local usable = {}
  for _, p in ipairs(st.plays) do
    if p.kind ~= "toggle" and ready(bot, view, st, p) then usable[#usable + 1] = p end
  end
  if #usable == 0 then return false end

  -- ---- 1. stay alive
  local tower_on_me = false
  for _, t in ipairs(scene.enemy_towers) do
    if t.targetId == me.id then tower_on_me = true end
  end
  for _, p in ipairs(usable) do
    if not (p.hostile and p.aim == "enemy") and p.channel == 0 then
      if p.heal > 0 and share < 0.6 and me.maxIntegrity - me.integrity >= math.min(p.heal, 150) * 0.6 then return done(p, self_cast(bot, p)) end
      if p.shield > 0 and ((share < 0.85 and under_fire) or tower_on_me) then return done(p, self_cast(bot, p)) end
    end
  end
  -- What walking cannot dodge, a dash or a blink can: sideways out of a shot, away from the centre of an area.
  local dodger = bot.dodger
  if dodger and dodger.reason == "cannot" and not me.disabled then
    for _, p in ipairs(usable) do
      if p.move == "aim" and not p.hostile and p.aim == "point" then
        for _, threat in ipairs(dodger.serious) do
          if threat.value >= 60 and dodge.will_hit(view, threat) then
            local dx, dy
            if threat.shape == "strip" or threat.shape == "rect" then
              dx, dy = -threat.uy, threat.ux
              if (me.x - threat.x) * dx + (me.y - threat.y) * dy < 0 then dx, dy = -dx, -dy end
            else
              dx, dy = me.x - threat.x, me.y - threat.y
            end
            if dx * dx + dy * dy > 1e-6 then return done(p, cl.cast_direction(p.id, dx, dy)) end
          end
        end
      end
    end
  end

  -- ---- 2 to 5: fights
  if #foes > 0 then
    local focus
    for _, e in ipairs(foes) do
      local in_reach = false
      for _, p in ipairs(usable) do
        if p.hostile and reaches(view, p, e, "operative") then
          in_reach = true
          break
        end
      end
      if in_reach then
        if held_ticks(e) > 0 or (st.lock_id == e.id and view.tick < st.lock_until) then
          focus = e
          break
        end
        if not focus or e.integrity < focus.integrity then focus = e end
      end
    end
    if focus then
      local f = focus
      local f_share = f.integrity / math.max(1, f.maxIntegrity)
      local held_for = math.max(held_ticks(f), st.lock_id == f.id and (st.lock_until - view.tick) or 0)
      local held = held_for > 0
      local can, plain, controls = {}, {}, {}
      for _, p in ipairs(usable) do
        if p.hostile and reaches(view, p, f, "operative") and (p.needsLow == 0 or f_share <= p.needsLow) then
          can[#can + 1] = p
          if p.needsLow == 0 and p.move ~= "target" and p.pull == 0 then
            plain[#plain + 1] = p
            if is_control(p) then controls[#controls + 1] = p end
          end
        end
      end
      local function by_damage(a, b)
        if a.damage ~= b.damage then return a.damage > b.damage end
        return a.id < b.id
      end
      -- 2. finish
      local finishers = {}
      for _, p in ipairs(can) do
        if p.needsLow > 0 then finishers[#finishers + 1] = p end
      end
      table.sort(finishers, by_damage)
      if finishers[1] then return done(finishers[1], cast_at(bot, view, finishers[1], f)) end
      table.sort(controls, function(a, b)
        local ha, hb = a.stun + a.root, b.stun + b.root
        if ha ~= hb then return ha > hb end
        return a.id < b.id
      end)
      local has_follow_up = false
      for _, q in ipairs(st.plays) do
        if q.damage > 0 and not is_control(q) then has_follow_up = true end
      end
      if held then
        -- 3. combine: while the target is held, what it could otherwise dodge goes first, then the rest.
        local follow = {}
        for _, q in ipairs(plain) do
          if not is_control(q) and q.damage > 0 and sure(bot, view, q, f, true) then follow[#follow + 1] = q end
        end
        table.sort(follow, function(a, b)
          local ta, tb = a.shape == "target" and 1 or 0, b.shape == "target" and 1 or 0
          if ta ~= tb then return ta < tb end
          return by_damage(a, b)
        end)
        if follow[1] then return done(follow[1], cast_at(bot, view, follow[1], f)) end
        -- A chain: the next control when this one is about to run out.
        if held_for <= 2 * window then
          for _, p in ipairs(controls) do
            if sure(bot, view, p, f, true) then
              st.lock_id = f.id
              st.lock_until = view.tick + math.floor((p.windup + p.delay + math.max(p.stun, p.root)) * hz + 0.5)
              return done(p, cast_at(bot, view, p, f))
            end
          end
        end
      else
        -- Control before damage: a sure control opens, and the follow-up comes while it lasts.
        for _, p in ipairs(controls) do
          local certain = sure(bot, view, p, f, false)
          if certain or (st.landed[p.id] or 0.5) >= 0.5 and (reserve_after(view, p) >= 0.4 or not has_follow_up) then
            if certain then
              st.lock_id = f.id
              st.lock_until = view.tick + math.floor((p.windup + p.delay + math.max(p.stun, p.root)) * hz + 0.5) + window
            else
              st.waiting[p.id] = view.tick
            end
            return done(p, cast_at(bot, view, p, f))
          end
        end
      end
      -- 4. poke: sure hits always; a dodgeable one only while its last ones have been landing on this opponent.
      local rest = {}
      for _, q in ipairs(plain) do
        if not is_control(q) then rest[#rest + 1] = q end
      end
      table.sort(rest, by_damage)
      for _, p in ipairs(rest) do
        if sure(bot, view, p, f, held) then return done(p, cast_at(bot, view, p, f)) end
      end
      for _, p in ipairs(rest) do
        local landed = st.landed[p.id] or 0.5
        if landed >= 0.45 and reserve_after(view, p) >= 0.6 - 0.5 * landed and not st.waiting[p.id] then
          st.waiting[p.id] = view.tick
          return done(p, cast_at(bot, view, p, f))
        end
      end
      -- 5. commit: only onto a target that is weaker, and not from a retreat.
      if f_share <= share + 0.15 and share > bot.style.retreat_at + 0.15 then
        for _, p in ipairs(can) do
          if p.move == "target" or p.pull > 0 then return done(p, cast_at(bot, view, p, f)) end
        end
      end
    end
    -- A gap closer with a free aim, toward a weaker target just out of reach.
    if nearest and nearest_d <= 14 and nearest.integrity / math.max(1, nearest.maxIntegrity) <= share + 0.1 and share > bot.style.retreat_at + 0.2 then
      for _, p in ipairs(usable) do
        if p.move == "aim" and p.hostile and nearest_d - nearest.radius <= p.moveDistance + math.max(p.reach, 2) then
          return done(p, cl.cast_point(p.id, nearest.x, nearest.y))
        end
      end
    end
  end

  -- ---- attack buffs and structure damage: while shooting at something that is worth it
  if me.order == "attack" and me.targetId and me.attackReadyIn <= 6 then
    local t = cl.unit(me.targetId)
    -- On a wave too, while the pool is full enough that the next fight loses nothing: a buff that waits for an
    -- Operative through a whole lane phase is a recharge wasted, and its price counts the attacks on Drones.
    if t and t.kind == "drone" and t.team ~= view.team and nearest_d > 10 and geo.dist(t.x, t.y, me.x, me.y) <= me.attackRange + t.radius + 0.5 then
      for _, p in ipairs(usable) do
        if p.attackBuff and not (p.hostile and p.shape ~= "attack") and not (p.shape == "attack" and not has(p.affects, "drone")) and reserve_after(view, p) >= 0.5 then
          if self_cast(bot, p) then return done(p, true) end
        end
      end
    end
    if t and t.kind ~= "drone" and geo.dist(t.x, t.y, me.x, me.y) <= me.attackRange + t.radius + 0.5 then
      local cls = (t.kind == "operative" or t.kind == "neutral") and t.kind or "structure"
      for _, p in ipairs(usable) do
        if p.attackBuff and not (p.hostile and p.shape ~= "attack") and not (p.shape == "attack" and not has(p.affects, cls)) then
          if cls == "operative" or reserve_after(view, p) >= 0.3 then
            if self_cast(bot, p) then return done(p, true) end
          end
        end
      end
      if cls == "structure" then
        for _, p in ipairs(usable) do
          if p.damage > 0 and p.move == "none" and has(p.affects, "structure") and reserve_after(view, p) >= 0.35 and reaches(view, p, t, "structure") then
            if cast_on_place(p, t.x, t.y, t) then return done(p, true) end
          end
        end
      end
    end
  end

  -- ---- 6. farm: areas and piercing shots on a wave or a camp
  for _, p in ipairs(usable) do
    if p.waveDamage > 0 and p.multi and p.move == "none" and p.channel == 0 and (nearest_d > 9 or p.windup <= 0.15) then
      if reserve_after(view, p) >= (shares_pool(st, p) and 0.5 or 0.05) then
        local x, y, unit, count
        if has(p.affects, "drone") then x, y, unit, count = best_group(bot, p, scene.enemy_drones, 3) end
        if not x and bot.role == "jungle" and has(p.affects, "neutral") then x, y, unit, count = best_group(bot, p, scene.neutrals, 2) end
        if x and (p.aim ~= "enemy" or (unit and has(p.castClasses, unit.kind))) then
          if cast_on_place(p, x, y, unit) then return done(p, true) end
        end
      end
    end
  end

  -- ---- neutral camp interaction: commandeer or bribe a visible neutral monster in range
  for _, p in ipairs(usable) do
    if p.neutralControl then
      for _, n in ipairs(scene.neutrals) do
        if n.integrity > 0 and reaches(view, p, n, "neutral") then
          if cast_on_place(p, n.x, n.y, n) then return done(p, true) end
        end
      end
    end
  end

  -- ---- stat buffs and haste that are not for fleeing: before a fight that is about to start
  if nearest and nearest_d <= 9 then
    for _, p in ipairs(usable) do
      if not p.hostile and p.heal == 0 and p.shield == 0 and p.move == "none" and (p.statBuff or p.haste) and reserve_after(view, p) >= 0.3 then
        if self_cast(bot, p) then return done(p, true) end
      end
    end
  end
  return false
end

--- generic.escape(bot, view) -> boolean
--- The pilot's `escape`: called while the bot is on its way home and not in its base. Shields, gets away with
--- a dash, a blink or a haste when an enemy Operative is near, holds or pushes whoever is chasing, and still
--- casts what lands for certain on the way out. True if a cast went out.
function G.escape(bot, view)
  local me = view.self
  if me.disabled or me.casting then return false end
  local st = state_of(bot, view)
  local usable = {}
  for _, p in ipairs(st.plays) do
    if p.kind ~= "toggle" and ready(bot, view, st, p) then usable[#usable + 1] = p end
  end
  if #usable == 0 then return false end
  local function done(p, ok)
    if ok then st.cast_at[p.id] = view.tick end
    return ok and true or false
  end
  local share = me.integrity / me.maxIntegrity
  local foes = by_distance(bot, bot.scene.enemy_ops)
  local nearest = foes[1]
  local nearest_d = nearest and geo.dist(nearest.x, nearest.y, me.x, me.y) or math.huge
  local under_fire = bot.tracker:hurt_within(1) or nearest_d <= 8
  -- The base heals: a heal is kept for the way back. A shield still catches what is coming now.
  for _, p in ipairs(usable) do
    if not (p.hostile and p.aim == "enemy") and p.channel == 0 and p.heal == 0 then
      if p.shield > 0 and share < 0.85 and under_fire then return done(p, self_cast(bot, p)) end
    end
  end
  if not nearest or nearest_d > 10 then return false end
  for _, p in ipairs(usable) do
    if p.move == "aim" and not p.hostile and not (p.groundMobility and me.rooted) then return done(p, cl.cast_point(p.id, bot.spawn_x, bot.spawn_y)) end
    if p.move == "away" and p.aim ~= "enemy" then return done(p, cl.cast_point(p.id, nearest.x, nearest.y)) end
    if p.haste and not p.hostile then return done(p, self_cast(bot, p)) end
  end
  for _, p in ipairs(usable) do
    if (is_control(p) or p.slow > 0 or p.push > 0) and p.pull == 0 and p.move ~= "target" and p.channel == 0 and reaches(view, p, nearest, "operative") then
      return done(p, cast_at(bot, view, p, nearest))
    end
  end
  local low = nearest.integrity / math.max(1, nearest.maxIntegrity)
  for _, p in ipairs(usable) do
    if p.damage > 0 and p.move == "none" and p.pull == 0 and p.channel == 0 and p.windup <= 0.3 and (p.needsLow == 0 or low <= p.needsLow) then
      if reaches(view, p, nearest, "operative") and sure(bot, view, p, nearest, held_ticks(nearest) > 0) then return done(p, cast_at(bot, view, p, nearest)) end
    end
  end
  return false
end

return G
