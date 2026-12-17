-- Tactics: when a bot casts which of its Programs. A bot lists its Programs with one tactic each (its kit);
-- once per window the first tactic that applies becomes a cast.
--
--   shot      a line skillshot at an enemy Operative, led by its walk; with farm = true also at Drone waves
--   target    a cast on an enemy Operative in range; with below = 0.4 only on one at or under that share
--   circle    a ground area, led like a shot; with farm = true also at Drone waves
--   nova      an area around the bot, when an enemy Operative stands in it
--   shield    when hurt (below, default 0.8) and under fire
--   heal      when hurt (below, default 0.6)
--   buff      while attacking an Operative, a structure or a camp
--   gapclose  a targeted dash onto an enemy the bot wants to fight
--   escape    a dash toward the own base, cast from common/home.lua while retreating with an enemy near
--
-- Ranges, speeds, wind-ups and costs are not repeated here: they are read from the Program's definition, so a
-- bot that rebuilds a Program in the shop keeps casting it correctly.
local cl = require("cyberlane")
local geo = require("cyberlane.geometry")
local programs = require("cyberlane.programs")
local resources = require("cyberlane.resources")

local tactics = {}

-- What a tactic needs to know about a Program, read once per build revision.
local facts = {}
local facts_revision = -1

local function fact(bot, view, id)
  if view.self.revision ~= facts_revision then
    facts, facts_revision = {}, view.self.revision
  end
  local f = facts[id]
  if f == nil then
    local def = cl.program(id)
    if not def then
      f = false
    else
      local line = programs.find(def, "del.line")
      local circle = programs.find(def, "del.circle")
      f = {
        def = def,
        range = programs.cast_range(def),
        windup = programs.cast_time(def),
        speed = line and line.speed or nil,
        width = line and line.width or nil,
        delay = circle and circle.delay or 0,
      }
    end
    facts[id] = f
  end
  return f or nil
end

local function nearest_enemy(bot, range)
  local me = bot.me
  local best, best_d
  for _, e in ipairs(bot.scene.enemy_ops) do
    local d = geo.gap(me, e)
    if d <= range and (not best or d < best_d or (d == best_d and e.id < best.id)) then best, best_d = e, d end
  end
  return best
end

-- The Drone of an enemy wave around which most others stand, if there are at least three in range.
local function wave_centre(bot, range)
  local me = bot.me
  local near = {}
  for _, d in ipairs(bot.scene.enemy_drones) do
    if geo.between(me, d) <= range then near[#near + 1] = d end
  end
  if #near < 3 then return nil end
  local best, best_n = nil, 0
  for _, d in ipairs(near) do
    local n = 0
    for _, o in ipairs(near) do
      if geo.dist2(d.x, d.y, o.x, o.y) <= 9 then n = n + 1 end
    end
    if n > best_n or (n == best_n and best and d.id < best.id) then best, best_n = d, n end
  end
  return best
end

-- The distance within which a walking target cannot leave a shot's path in time: it needs (half width + its
-- radius) / its speed to step out, and has the wind-up plus the flight minus its reaction to do it. This is the
-- same sum the price function does. A script reacts in two command windows.
local function safe_distance(bot, f, foe)
  local init = bot.init
  local reaction = 2 * init.windowTicks / init.tickRate
  local speed = math.max(0.1, foe.moveSpeed)
  return f.speed * ((f.width / 2 + foe.radius) / speed + reaction - f.windup)
end
tactics.safe_distance = safe_distance

local function hurt(bot)
  return bot.me.integrity / bot.me.maxIntegrity
end

local function under_fire(bot)
  return bot.tracker:hurt_within(1) or nearest_enemy(bot, 8) ~= nil
end

-- One tactic. Returns true if it cast. `leaving` is true on the way home: then only what lands for certain is
-- cast (a shot from inside its safe distance, whatever the kit says), and nothing that commits to a fight, heals
-- or farms.
local function try(bot, view, k, leaving)
  local me = bot.me
  local f = fact(bot, view, k.id)
  if not f or not resources.ready(view, k.id) then return false end
  if k.when and not k.when(bot, view) then return false end
  local use = k.use
  local range = k.range or f.range
  if use == "shot" or use == "circle" then
    local foe = nearest_enemy(bot, range * 0.92)
    if foe then
      -- A shot from further than the safe distance is a shot a script can walk out of. It is still worth
      -- firing at a target that stands still, casts or is held, and at one that has not shown that it dodges.
      if use == "shot" and (leaving or (k.sure and bot.style.sure ~= false)) and not (foe.disabled or foe.rooted or foe.casting) and geo.between(me, foe) > safe_distance(bot, f, foe) then
        return false
      end
      local delay = f.windup + bot.init.windowTicks / bot.init.tickRate
      local x, y
      if use == "shot" then
        x, y = bot.tracker:aim(me, foe, f.speed or 20, delay)
      else
        x, y = bot.tracker:lead(foe, delay + f.delay)
      end
      return cl.cast_point(k.id, x, y)
    end
    if k.farm and not leaving and resources.bandwidth_share(view) > 0.6 then
      local wave = wave_centre(bot, range * 0.9)
      if wave then return cl.cast_point(k.id, wave.x, wave.y) end
    end
  elseif use == "target" or (use == "gapclose" and not leaving) then
    local foe = nearest_enemy(bot, range - 0.2)
    if foe and (not k.below or foe.integrity <= k.below * foe.maxIntegrity) then
      -- A gap closer commits the bot to the fight: only onto a target that is weaker, and not from a retreat.
      local wants = use == "target" or (bot.mode == "field" and foe.integrity / foe.maxIntegrity <= hurt(bot) + 0.15 and hurt(bot) > bot.style.retreat_at + 0.15)
      if wants then return cl.cast_target(k.id, foe) end
    end
  elseif use == "nova" then
    if nearest_enemy(bot, range * 0.85) then return cl.cast(k.id) end
  elseif use == "shield" then
    if hurt(bot) < (k.below or 0.8) and under_fire(bot) then return cl.cast(k.id) end
  elseif use == "heal" then
    -- On the way home the base heals; the charge is worth more on the way back.
    if not leaving and hurt(bot) < (k.below or 0.6) then return cl.cast(k.id) end
  elseif use == "buff" then
    if not leaving and me.order == "attack" and me.targetId and me.attackReadyIn <= 6 then
      local t = cl.unit(me.targetId)
      -- Worth it against Operatives, structures and camps, not against a Drone.
      if t and t.kind ~= "drone" and geo.gap(me, t) <= me.attackRange + 0.5 then return cl.cast(k.id) end
    end
  end
  return false
end

--- tactics.cast(bot, view, kit) -> boolean
--- Casts the first Program of the kit whose tactic applies. True if a cast went out.
function tactics.cast(bot, view, kit)
  for i = 1, #kit do
    if kit[i].use ~= "escape" and try(bot, view, kit[i]) then return true end
  end
  return false
end

--- tactics.escape(bot, view, kit) -> boolean
--- Casts the kit's escape toward the own base if an enemy Operative is within 8 m. True if a cast went out.
function tactics.escape(bot, view, kit)
  local me = bot.me
  if me.rooted or me.disabled or me.casting then return false end
  for i = 1, #kit do
    local k = kit[i]
    if k.use == "escape" and resources.ready(view, k.id) and nearest_enemy(bot, 8) then
      return cl.cast_point(k.id, bot.spawn_x, bot.spawn_y)
    end
  end
  return false
end

--- tactics.retreat(bot, view, kit) -> boolean
--- The way home with an enemy Operative near. The kit's escape comes first; after that the bot still casts what
--- lands for certain on whoever is chasing: casts on a unit, the area around it, a ground area, a shot from
--- inside its safe distance, the shield. Leaving does not mean holding fire: a stun on the chaser is the best
--- escape a build has. With the style `flee = false` only the escape is cast. True if a cast went out.
function tactics.retreat(bot, view, kit)
  if tactics.escape(bot, view, kit) then return true end
  if bot.style.flee == false then return false end
  local me = bot.me
  if me.disabled or me.casting then return false end
  for i = 1, #kit do
    if kit[i].use ~= "escape" and try(bot, view, kit[i], true) then return true end
  end
  return false
end

return tactics
