-- The jungle role: clear camps by what they are worth for the time they take, and spend a while on the lane
-- after every few camps.
--
-- A camp's state is learned only by looking: one that is found empty is assumed to return one respawn later
-- (the respawn times are published numbers). Camp members pay their Credits to whoever lands the killing blow,
-- and nobody else is shooting at them, so there is nothing to forecast: the lowest member is shot first.
--
-- Worth: the Credits of the camp plus, for a buff camp, a guess of what the buff is worth to this build (the
-- pickup falls at the camp's post and is collected by common/objectives.lua). Time: the walk and the clear.
-- The camp with the most worth per second is next. Buff camps of the enemy half are on the list too, once the
-- match is a few minutes old and while the bot is healthy and unobserved: a buff taken there is one the enemy
-- does not have.
local geo = require("cyberlane.geometry")
local targeting = require("cyberlane.targeting")
local objectives = require("common.objectives")

local jungle = {}

-- Radius around a camp's post within which neutrals count as its members.
local CAMP_RADIUS = 6
local CAMPS_PER_LANE_VISIT = 3
local LANE_VISIT_SECONDS = 45
-- What a buff is counted as, in Credits, when a camp is chosen. First guesses; the balance rounds measure them.
local BUFF_WORTH = { BITE = 70, ESCORT = 40, OVERCLOCK = 70 }
-- OVERCLOCK on a build without charges only keeps it from the enemy.
local BUFF_WORTH_UNUSED = 15
-- The enemy half: from this match time on, with at least this share of Integrity, and no enemy this close.
local INVADE_AFTER_SECONDS = 240
local INVADE_SHARE = 0.7
local INVADE_CLEAR = 18
-- Seconds an enemy camp is left alone after the bot was driven off it.
local INVADE_RETRY_SECONDS = 30
-- A walk through the alleys is longer than the straight line.
local DETOUR = 1.3

local function ticks(bot, seconds)
  return math.floor(seconds * bot.init.tickRate + 0.5)
end

--- jungle.start(bot)
--- Sets up the memory of the camps of the map. Called by the pilot in on_start.
function jungle.start(bot)
  local init = bot.init
  local camps = init.balance.camps
  local first = ticks(bot, camps.firstSpawnSeconds)
  bot.camps = {}
  for _, c in ipairs(init.map.camps) do
    local kind = camps.types[c.type]
    if kind then
      bot.camps[#bot.camps + 1] = {
        type = c.type, x = c.x, y = c.y, buff = c.buff, own = c.side == init.team, next_up = first,
        respawn = ticks(bot, kind.respawnSeconds or camps.respawnSeconds),
      }
    end
  end
  bot.duty = { cleared = 0, lane_until = 0 }
end

local function members(bot, camp)
  local out = {}
  for _, e in ipairs(bot.scene.neutrals) do
    if e.subtype == camp.type and geo.dist(e.x, e.y, camp.x, camp.y) <= CAMP_RADIUS then out[#out + 1] = e end
  end
  return out
end

local function my_rate(bot)
  local me = bot.me
  return me.attackDamage * bot.init.tickRate / me.attackCooldown
end

-- Integrity the bot wants before it starts a camp, from the published camp numbers.
local function integrity_needed(bot, camp)
  local balance = bot.init.balance
  local kind = balance.camps.types[camp.type]
  local me = bot.me
  local clear_time = kind.count * kind.integrity / my_rate(bot)
  local base = balance.mitigation.base
  local incoming = kind.count * kind.attack.damage * kind.attack.attacksPerSecond * base / (base + me.plating)
  -- Members die one after another, so on average a bit more than half of them are hitting.
  return incoming * clear_time * 0.6 + me.maxIntegrity * bot.style.retreat_at
end

local function charged_programs(me)
  for _, p in ipairs(me.programs) do
    if p.maxCharges > 0 then return true end
  end
  return false
end

-- What clearing the camp is worth to me, in Credits: its Credits, and its buff if the buffs are in play.
local function worth(bot, camp)
  local balance = bot.init.balance
  local kind = balance.camps.types[camp.type]
  local total = kind.count * kind.credits
  local data = camp.buff and bot.objectives and bot.objectives.buffs and balance.buffs[camp.buff] or nil
  if data and data.implemented then
    local buff = BUFF_WORTH[camp.buff] or 40
    if camp.buff == "OVERCLOCK" and not charged_programs(bot.me) then buff = BUFF_WORTH_UNUSED end
    -- A buff I hold for most of its length already adds little.
    for _, b in ipairs(bot.me.buffs) do
      if b.name == camp.buff and b.ticksLeft > 0.5 * data.durationSeconds * bot.init.tickRate then buff = buff * 0.25 end
    end
    total = total + buff
  end
  return total
end

-- Worth per second of walking there and clearing it.
local function score(bot, camp)
  local me = bot.me
  local kind = bot.init.balance.camps.types[camp.type]
  local walk = geo.dist(me.x, me.y, camp.x, camp.y) * DETOUR / math.max(1, me.moveSpeed)
  local clear = kind.count * kind.integrity / my_rate(bot)
  return worth(bot, camp) / (walk + clear + 3)
end

-- May the bot go for a camp of the enemy half right now? Only buff camps, only healthy, only unobserved.
local function may_invade(bot, view, camp)
  if not bot.objectives or not bot.objectives.buffs or not camp.buff then return false end
  local data = bot.init.balance.buffs[camp.buff]
  if not data or not data.implemented then return false end
  local me = bot.me
  if view.timeSeconds < INVADE_AFTER_SECONDS or me.integrity < me.maxIntegrity * INVADE_SHARE then return false end
  return targeting.count_near(bot.scene.enemy_ops, me.x, me.y, INVADE_CLEAR) == 0
end

--- jungle.step(bot, view) -> boolean
--- One window in the jungle. False if the bot should play its lane in this window instead (a lane visit, a
--- mech to walk with, or no camp is up).
function jungle.step(bot, view)
  local me, duty = bot.me, bot.duty
  for _, camp in ipairs(bot.camps) do
    local seen = members(bot, camp)
    if #seen > 0 then
      camp.next_up = math.min(camp.next_up, view.tick)
    elseif geo.dist(me.x, me.y, camp.x, camp.y) < 4 and view.tick >= camp.next_up then
      camp.next_up = view.tick + camp.respawn
      -- After every few camps the jungler spends a while on its lane.
      duty.cleared = duty.cleared + 1
      if duty.cleared % CAMPS_PER_LANE_VISIT == 0 then duty.lane_until = view.tick + LANE_VISIT_SECONDS * bot.init.tickRate end
    end
  end
  if objectives.mech_lane(bot, view) then return false end
  if view.tick < duty.lane_until then return false end
  local pick, pick_score
  for _, camp in ipairs(bot.camps) do
    if view.tick >= camp.next_up and (camp.own or may_invade(bot, view, camp)) then
      local s = score(bot, camp)
      if not pick or s > pick_score then pick, pick_score = camp, s end
    end
  end
  if not pick then return false end
  -- Driven off a camp of the enemy half: leave it alone for a while.
  if not pick.own then
    local scene = bot.scene
    local enemies = targeting.count_near(scene.enemy_ops, me.x, me.y, 12)
    if enemies > 1 + targeting.count_near(scene.ally_ops, me.x, me.y, 12) then
      pick.next_up = view.tick + ticks(bot, INVADE_RETRY_SECONDS)
      return false
    end
  end
  local seen = members(bot, pick)
  if #seen == 0 then
    bot:walk(pick.x, pick.y)
    return true
  end
  local untouched = true
  for _, e in ipairs(seen) do
    if e.integrity < e.maxIntegrity then untouched = false end
  end
  -- Do not start a camp that would have to be abandoned half way: heal first.
  if untouched and me.integrity < integrity_needed(bot, pick) and me.integrity < me.maxIntegrity * 0.95 then
    bot.mode = "home"
    bot:walk(bot.spawn_x, bot.spawn_y)
    return true
  end
  -- A member my shot will kill first (the last hit pays), otherwise the lowest.
  local target = bot.forecast:pick(view, seen) or targeting.lowest(seen)
  bot:attack(target, nil)
  return true
end

return jungle
