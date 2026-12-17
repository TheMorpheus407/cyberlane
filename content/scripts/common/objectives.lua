-- Neutral objectives, for every role: buff pickups, the Relay, the Wrecker and its mech.
--
-- A team of scripts has no voice channel, but every member reads the same team view. So each question below is
-- answered from what the whole team sees (positions and Integrity of allies, the public state of the
-- objectives, the kill feed), and every member reaches the same answer about who goes:
--
--   pickups  the ally nearest to a pickup takes it, if it is close enough for its role and the place is safe;
--   Relay    the nearest fit ally captures it when it is free or the enemy's and not locked; while the team
--            holds it and the mast shows an enemy capture, as many allies as there are enemies go to defend;
--   Wrecker  up to three fit allies near enough go when the team outnumbers the enemy by two (after a won
--            fight) and can afford its fire, or when the enemy has it low; they gather outside its leash, start
--            together, and leave when they are outnumbered at the pit or too hurt;
--   mech     when a Wrecker is taken (the lane is announced) the jungle role plays that lane for a while.
--
-- Everything here is ordinary script code on top of the view: copy it, change it, or leave it out.
local geo = require("cyberlane.geometry")
local programs = require("cyberlane.programs")
local targeting = require("cyberlane.targeting")

local objectives = {}

-- Metres a role walks for a pickup.
local PICKUP_REACH = { lane = 14, jungle = 34 }
-- Metres a role walks to capture or defend the Relay.
local RELAY_REACH = { lane = 40, jungle = 90 }
-- Seconds before the Relay is tried again after the place was given up.
local RETRY_SECONDS = 20
-- Largest group that goes for the Wrecker, the metres its members may be away, and the share of Integrity a
-- member needs to be counted as fit.
local WRECKER_PARTY = 3
local WRECKER_REACH = 75
local FIT_SHARE = 0.6
-- Seconds a call for the Wrecker stands once made, and seconds the group waits for its members.
local COMMIT_SECONDS = 40
local GATHER_SECONDS = 14
-- Seconds the jungle role plays the lane of a mech.
local MECH_SECONDS = 70

--- objectives.start(bot)
--- Sets up the memory. Called by the pilot in on_start.
function objectives.start(bot)
  bot.obj = { relay = nil, wrecker = nil, unit = nil, pickups = {}, sensors = {}, team = {}, retry = 0, block = 0, commit = nil, gather = nil, mech = nil }
end

-- One pass over the view: the objectives, the pickups and enemy Sensors in sight, and the team as a list of
-- { x, y, integrity, maxIntegrity, seat, id } with myself first.
local function scan(bot, view)
  local o, me = bot.obj, bot.me
  o.relay, o.wrecker, o.unit = nil, nil, nil
  for _, it in ipairs(view.objectives) do
    if it.type == "relay" then o.relay = it elseif it.type == "wrecker" then o.wrecker = it end
  end
  local pickups, sensors = {}, {}
  for _, e in ipairs(view.entities) do
    if e.kind == "pickup" then
      pickups[#pickups + 1] = e
    elseif e.kind == "sensor" and e.team ~= view.team then
      sensors[#sensors + 1] = e
    elseif e.kind == "neutral" and e.subtype == "wrecker" then
      o.unit = e
    end
  end
  o.pickups, o.sensors = pickups, sensors
  local team = { { x = me.x, y = me.y, integrity = me.integrity, maxIntegrity = me.maxIntegrity, seat = me.seat, id = me.id } }
  for _, a in ipairs(bot.scene.ally_ops) do team[#team + 1] = a end
  o.team = team
  for _, ev in ipairs(view.events) do
    if ev.type == "objective" and ev.objective == "wrecker" and ev.change == "taken" and ev.lane then
      o.mech = { lane = ev.lane, ours = ev.team == view.team, until_tick = view.tick + MECH_SECONDS * bot.init.tickRate }
      o.commit, o.gather = nil, nil
    end
  end
end

-- My place among the living allies by distance to a point: 1 is the nearest. `fit` (a share of Integrity)
-- leaves out allies below it; ties go to the lower seat. Everybody on the team computes the same list.
local function rank(bot, x, y, fit)
  local me = bot.me
  local mine = geo.dist2(me.x, me.y, x, y)
  local place = 1
  for i = 2, #bot.obj.team do
    local a = bot.obj.team[i]
    if not fit or a.integrity >= a.maxIntegrity * fit then
      local d = geo.dist2(a.x, a.y, x, y)
      if d < mine or (d == mine and a.seat < me.seat) then place = place + 1 end
    end
  end
  return place
end

local function charged_programs(me)
  for _, p in ipairs(me.programs) do
    if p.maxCharges > 0 then return true end
  end
  return false
end

local function holds(me, name)
  for _, b in ipairs(me.buffs) do
    if b.name == name then return b.ticksLeft end
  end
  return 0
end

-- Is this pickup worth my walk? A buff I hold for longer already is taken only to keep it from an enemy;
-- OVERCLOCK does nothing for a build without charges, so it is left to an ally who has some, if one is near.
local function wanted(bot, p)
  local me, scene = bot.me, bot.scene
  local buff = p.buffs[1]
  if not buff then return false end
  local enemy_near = targeting.count_near(scene.enemy_ops, p.x, p.y, 15) > 0
  if holds(me, buff.name) >= buff.ticksLeft and not enemy_near then return false end
  if buff.name == "OVERCLOCK" and not charged_programs(me) and not enemy_near then
    for _, a in ipairs(scene.ally_ops) do
      local info = bot.view.players[a.seat + 1]
      if info and info.programs and #info.programs > 0 and geo.dist(a.x, a.y, p.x, p.y) <= 20 then return false end
    end
  end
  return true
end

local function grab(bot, view)
  local me, scene = bot.me, bot.scene
  local reach = PICKUP_REACH[bot.role] or PICKUP_REACH.lane
  local best, best_d
  for _, p in ipairs(bot.obj.pickups) do
    local d = geo.dist(me.x, me.y, p.x, p.y)
    local in_time = d / math.max(1, me.moveSpeed) * bot.init.tickRate + 15 < p.expiresIn
    if d <= reach and in_time and (not best or d < best_d) and rank(bot, p.x, p.y) == 1 and wanted(bot, p) then
      local enemies = targeting.count_near(scene.enemy_ops, p.x, p.y, 9)
      local allies = 1 + targeting.count_near(scene.ally_ops, p.x, p.y, 9)
      if enemies <= allies and not bot.dangerous(bot, p.x, p.y) then best, best_d = p, d end
    end
  end
  if not best then return false end
  bot.doing = "pickup"
  bot:walk(best.x, best.y)
  return true
end

-- Where to stand at an objective: on the side of my own base.
local function side_point(bot, it, metres)
  local dir = bot.init.team == "A" and -1 or 1
  return it.x + dir * metres, it.y
end

local function relay(bot, view)
  local o, me, scene = bot.obj, bot.me, bot.scene
  local r = o.relay
  if not r or not r.up then return false end
  local hz = bot.init.tickRate
  local d = geo.dist(me.x, me.y, r.x, r.y)
  if d > (RELAY_REACH[bot.role] or RELAY_REACH.lane) then return false end
  if me.integrity < me.maxIntegrity * (bot.style.retreat_at + 0.15) then return false end
  local enemies = targeting.count_near(scene.enemy_ops, r.x, r.y, r.captureRadius + 6)
  if r.owner == view.team then
    -- Ours. The mast shows a capture in progress; as many of us as there are of them go and stand in it.
    if not r.capturingTeam or r.capturingTeam == view.team then return false end
    if rank(bot, r.x, r.y, 0.4) > math.min(3, math.max(1, enemies)) then return false end
  else
    local walk_ticks = d / math.max(1, me.moveSpeed) * hz
    if r.lockedUntilTick and r.lockedUntilTick - view.tick > walk_ticks then return false end
    if view.tick < o.retry then return false end
    if rank(bot, r.x, r.y, 0.5) > 1 then return false end
  end
  local allies = 1 + targeting.count_near(scene.ally_ops, r.x, r.y, 12)
  if enemies > allies then
    o.retry = view.tick + RETRY_SECONDS * hz
    return false
  end
  local x, y = side_point(bot, r, 3)
  local foe = enemies > 0 and targeting.focus(view, scene.enemy_ops, { extra = 3 }) or nil
  bot.doing = "relay"
  if foe then
    bot:attack(foe, { x = x, y = y })
  else
    bot:walk(x, y)
  end
  return true
end

-- Damage per second of a player's basic attacks, from its public build.
local function attack_rate(bot, seat)
  local info = bot.view.players[seat + 1]
  if not info then return 0 end
  local stats = programs.stats(info, bot.init.balance)
  return stats.weaponPower * stats.attacksPerSecond
end

local function wrecker(bot, view)
  local o, me, scene = bot.obj, bot.me, bot.scene
  local w = o.wrecker
  if not w or not w.up then
    o.commit, o.gather = nil, nil
    return false
  end
  local hz = bot.init.tickRate
  if view.tick < o.block then return false end
  local data = bot.init.balance.objectives.wrecker
  -- The group: the fit allies near enough, nearest first, at most three. Every member computes the same.
  local group = {}
  for _, a in ipairs(o.team) do
    local d = geo.dist(a.x, a.y, w.x, w.y)
    if a.integrity >= a.maxIntegrity * FIT_SHARE and d <= WRECKER_REACH then group[#group + 1] = { a = a, d = d } end
  end
  table.sort(group, function(p, q)
    if p.d ~= q.d then return p.d < q.d end
    return p.a.seat < q.a.seat
  end)
  local size = math.min(WRECKER_PARTY, #group)
  local member = false
  local rate, weakest = 0, math.huge
  for i = 1, size do
    local a = group[i].a
    if a.seat == me.seat then member = true end
    rate = rate + attack_rate(bot, a.seat)
    weakest = math.min(weakest, a.integrity)
  end
  local at_pit = 0
  for _, a in ipairs(o.team) do
    if geo.dist(a.x, a.y, w.x, w.y) <= 16 then at_pit = at_pit + 1 end
  end
  local enemies_at_pit = targeting.count_near(scene.enemy_ops, w.x, w.y, 16)
  local unit = o.unit
  local left = unit and unit.integrity or data.neutral.integrity
  local low = unit and unit.integrity < unit.maxIntegrity * 0.3

  if o.commit and view.tick < o.commit then
    -- Under way: leave when outnumbered at the pit (unless it is almost down) or when I am too hurt.
    if (enemies_at_pit > at_pit and not low) or me.integrity < me.maxIntegrity * (bot.style.retreat_at + 0.1) then
      o.commit, o.gather = nil, nil
      o.block = view.tick + RETRY_SECONDS * hz
      return false
    end
  else
    o.commit, o.gather = nil, nil
    if not member or size < 2 or rate <= 0 then return false end
    local base = bot.init.balance.mitigation.base
    local seconds = left / rate
    local fire = data.neutral.attack.damage * data.neutral.attack.attacksPerSecond * base / (base + me.plating)
    local affordable = seconds * fire / size <= weakest * 0.5
    local allies_alive = 0
    for _, p in ipairs(view.players) do
      if p.team == view.team and p.alive then allies_alive = allies_alive + 1 end
    end
    local outnumber = scene.enemies_alive <= allies_alive - 2
    local contested = unit ~= nil and unit.integrity < unit.maxIntegrity * 0.45 and enemies_at_pit <= size
    -- Measured (docs/balance/m5-objectives.md): going for it at even numbers, just because the group is quick
    -- enough, cost a team more farm than the mech returned. So: after a won fight, or to take it from the enemy.
    if not (affordable and seconds <= 40 and outnumber) and not contested then return false end
    o.commit = view.tick + COMMIT_SECONDS * hz
    o.gather = view.tick + GATHER_SECONDS * hz
  end

  bot.doing = "wrecker"
  -- Start together: wait outside its leash until the group is there, it is being fought already, or the wait
  -- has been long enough.
  local started = unit ~= nil and unit.integrity < unit.maxIntegrity
  if not started and at_pit < size and view.tick < o.gather then
    local x, y = side_point(bot, w, data.leashRange + 2.5)
    bot:walk(x, y)
    return true
  end
  if unit then
    local x, y = side_point(bot, w, me.attackRange)
    bot:attack(unit, { x = x, y = y })
  else
    local x, y = side_point(bot, w, me.attackRange)
    bot:walk(x, y)
  end
  return true
end

-- An enemy Sensor whose holder is out of sight (in cover, around a corner) gives the holder away and keeps
-- watching: shoot it down when nothing else is going on.
local function sensor(bot, view)
  local me, scene = bot.me, bot.scene
  if #bot.obj.sensors == 0 or #scene.enemy_ops > 0 then return false end
  if bot.role ~= "jungle" and #scene.enemy_drones > 0 then return false end
  for _, s in ipairs(bot.obj.sensors) do
    if s.sourceId == nil and targeting.in_reach(me, s, 0) then
      bot.doing = "sensor"
      bot:attack(s, nil)
      return true
    end
  end
  return false
end

--- objectives.step(bot, view) -> boolean
--- One window of objective play. True if it gave this window's orders; false leaves the window to the role.
function objectives.step(bot, view)
  scan(bot, view)
  if #view.objectives == 0 and #bot.obj.pickups == 0 and #bot.obj.sensors == 0 then return false end
  local play = bot.objectives
  return (play.buffs and grab(bot, view)) or (play.wrecker and wrecker(bot, view)) or (play.relay and relay(bot, view)) or sensor(bot, view)
end

--- objectives.mech_lane(bot, view) -> lane id or nil
--- The lane the jungle role should play right now because a Wrecker's mech walks it (ours to push with it,
--- the enemy's to stop it).
function objectives.mech_lane(bot, view)
  local m = bot.obj and bot.obj.mech
  if m and view.tick < m.until_tick and bot.lines[m.lane] then return m.lane end
  return nil
end

return objectives
