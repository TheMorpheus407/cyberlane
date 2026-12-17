-- Lane play: last hits, denies, fights, sieges, pushing, and otherwise a place behind the own Drones.
--
-- The order of the questions is the plan. Each one either gives an order for this window or passes on:
--
--   1. A tower shoots at me and I cannot afford it: out of its range.
--   2. An enemy wave with nothing between it and me: back.
--   3. A last hit is there: take it. It costs one shot.
--   4. The lane's objective is close, or nobody is alive to defend it: siege. Damage to a structure stays.
--   5. An enemy Operative in reach and the fight looks good: fight, at the edge of my range.
--   6. Outnumbered: back.
--   7. A structure in reach.
--   8. A last hit is coming up within one attack: keep the attack for it, and keep position.
--   9. One of our Drones is about to die: deny it.
--  10. Drones to push, then the walk to the objective.
--  11. Nothing to do: stand a little behind the foremost Drone of my wave.
local geo = require("cyberlane.geometry")
local orbwalk = require("cyberlane.orbwalk")
local retreat = require("cyberlane.retreat")
local targeting = require("cyberlane.targeting")
local objectives = require("common.objectives")

local lane = {}

-- With no enemy Operative in sight near the tower, less fire has to be affordable; with every enemy dead, the
-- tower is the only thing shooting.
local TANK_UNDEFENDED = 5
local TANK_FREE = 2.5
-- Once a siege is under way the bot stays until this little is left.
local TANK_STAY = 1.5
-- Distance within which an attackable objective comes before the wave.
local OBJECTIVE_PULL = 18

local function count_near(list, x, y, range)
  return targeting.count_near(list, x, y, range)
end

-- Seconds of a tower's fire I can take before I would reach my retreat threshold.
local function tank_seconds(bot, tower)
  return retreat.tower_seconds(bot.view, tower, bot.style.retreat_at)
end

-- A point is dangerous if an enemy tower covers it, unless at least two of our Drones keep the tower busy or I
-- am sturdy enough to take its fire for a while.
local function dangerous(bot, x, y)
  local scene, me = bot.scene, bot.me
  for _, t in ipairs(scene.enemy_towers) do
    if geo.dist(x, y, t.x, t.y) <= t.attackRange + me.radius + 1 then
      local defended = count_near(scene.enemy_ops, t.x, t.y, t.attackRange + 6) > 0
      -- A group brings the tower down sooner and shares its fire, so each member needs less.
      local group = 1 + count_near(scene.ally_ops, me.x, me.y, 10)
      local need = scene.enemies_alive == 0 and TANK_FREE or (defended and bot.style.siege_seconds or TANK_UNDEFENDED) / group
      if tank_seconds(bot, t) < (bot.sieging and TANK_STAY or need) then
        if t.targetId == me.id then return true end
        if retreat.tower_cover(bot.view, t) < 2 then return true end
      end
    end
  end
  return false
end
lane.dangerous = dangerous

local function stand_point(bot, target)
  local x, y = orbwalk.stand_point(bot.me, target)
  return x, y
end

-- A target can be engaged if the place I would shoot it from is not dangerous.
local function engageable(bot, target)
  local x, y = stand_point(bot, target)
  return not dangerous(bot, x, y)
end

local function formation_point(bot, at)
  local x, y = geo.point_at(bot.line, at)
  local ux, uy = geo.lane_direction(bot.line, at)
  return x - uy * bot.lateral, y + ux * bot.lateral
end

local function fall_back(bot, metres)
  local me = bot.me
  local s = geo.progress(bot.line, me.x, me.y)
  local x, y = formation_point(bot, math.max(4, s - metres))
  bot.sieging = false
  bot:walk(x, y)
end

-- The enemy structure this lane is working on: the one structure of the lane that can be damaged right now, or
-- the Core once the lane's Gate is down.
local function objective_of(bot)
  local gate_down, core = false, nil
  for _, t in ipairs(bot.view.structures) do
    if t.team ~= bot.view.team then
      if t.kind == "core" then core = t end
      if t.lane == bot.line.id then
        if t.status == "up" and t.vulnerable then return t end
        if t.kind == "gate" and t.status ~= "up" then gate_down = true end
      end
    end
  end
  if gate_down and core and core.status == "up" and core.vulnerable then return core end
  return nil
end

-- The whole team converges on a lane whose enemy Gate is down: that is the way to the Core while it is open.
-- Structure states are public, so every bot of a team reaches the same decision without talking.
local function choose_lane(bot)
  local focus
  for _, t in ipairs(bot.view.structures) do
    if t.team ~= bot.view.team and t.kind == "gate" and t.status ~= "up" and t.lane then
      if t.lane == bot.home_lane then
        focus = t.lane
        break
      end
      focus = focus or t.lane
    end
  end
  -- The jungle role joins the lane of a Wrecker's mech for a while (common/objectives.lua), unless a Gate is down.
  local mech = bot.role == "jungle" and bot.obj and objectives.mech_lane(bot, bot.view) or nil
  bot.line = bot.lines[focus or mech or bot.home_lane] or bot.line
end

-- Where to stand when there is nothing to shoot: a little behind the foremost Drone of my wave, shifted
-- sideways; without Drones, at my foremost tower. Never back just because the Drones ahead have died, and
-- never into a tower I cannot afford.
local function hold_point(bot)
  local scene, me, line = bot.scene, bot.me, bot.line
  local front = -1
  for _, d in ipairs(scene.ally_drones) do
    if d.lane == line.id then
      local p = geo.progress(line, d.x, d.y)
      if p > front then front = p end
    end
  end
  local anchor = 8
  for _, t in ipairs(scene.own_towers) do
    if t.lane == line.id then
      local p = geo.progress(line, t.x, t.y)
      if p > anchor then anchor = p end
    end
  end
  local here = geo.progress(line, me.x, me.y)
  local want = front < 0 and math.max(anchor - 2, here) or math.max(front - bot.style.standoff, here, 6)
  local x, y = geo.point_at(line, want)
  for _ = 1, 10 do
    if not dangerous(bot, x, y) then break end
    want = want - 3
    x, y = geo.point_at(line, want)
  end
  return formation_point(bot, want)
end
lane.hold_point = hold_point

local function siege(bot, objective)
  bot.sieging = true
  if objective.visible then
    bot:attack(objective, nil)
  else
    local x, y = stand_point(bot, objective)
    bot:walk(x, y)
  end
end

--- lane.step(bot, view)
--- One window on the lane. What it decided is left in bot.doing as a word or two, for a script's own log.
function lane.step(bot, view)
  choose_lane(bot)
  local scene, me, style = bot.scene, bot.me, bot.style
  local forecast = bot.forecast
  local was_sieging = bot.sieging
  bot.sieging = false

  -- 1. A tower is shooting at me and I cannot afford it.
  for _, t in ipairs(scene.enemy_towers) do
    if t.targetId == me.id and tank_seconds(bot, t) < (was_sieging and TANK_STAY or style.siege_seconds) then
      bot.doing = "leave tower"
      return fall_back(bot, 10)
    end
  end
  bot.sieging = was_sieging

  -- 2. An enemy wave with nothing between it and me.
  local allies_close = count_near(scene.ally_drones, me.x, me.y, 10)
  local threats = count_near(scene.enemy_drones, me.x, me.y, 8)
  local own_tower_close = count_near(scene.own_towers, me.x, me.y, 8) > 0
  local sturdy = me.integrity > threats * 60 + me.maxIntegrity * style.retreat_at
  if threats >= 3 and allies_close == 0 and not own_tower_close and not sturdy then
    bot.doing = "leave wave"
    return fall_back(bot, 8)
  end

  local hold = { x = 0, y = 0 }
  hold.x, hold.y = hold_point(bot)

  -- 3. A last hit. Candidates are the Drones I could shoot from a place that is safe to stand in.
  local reachable = {}
  for _, d in ipairs(scene.enemy_drones) do
    if targeting.in_reach(me, d, 4) and engageable(bot, d) then reachable[#reachable + 1] = d end
  end
  local kill = forecast:pick(view, reachable)
  if kill then
    bot.doing = "last hit"
    return bot:attack(kill, hold)
  end

  -- 4. The objective comes before fights and before the wave when it is close or when nobody is alive to
  -- defend it: damage to a structure is permanent, and a defender in its base heals faster than it is hurt.
  local objective = objective_of(bot)
  if objective and engageable(bot, objective) then
    local d = geo.dist(objective.x, objective.y, me.x, me.y)
    if scene.enemies_alive == 0 or d <= me.attackRange + objective.radius + OBJECTIVE_PULL then
      bot.doing = "siege"
      return siege(bot, objective)
    end
  end

  -- 5. A fight. Whoever is shooting at me comes first; otherwise the enemy that falls fastest.
  local enemies_near = count_near(scene.enemy_ops, me.x, me.y, 10)
  local allies_near = 1 + count_near(scene.ally_ops, me.x, me.y, 10)
  local attacker = bot.tracker:attacked_within(2)
  local foe = targeting.focus(view, scene.enemy_ops, { extra = 4, prefer = attacker })
  if foe then
    local px, py = stand_point(bot, foe)
    local tower_ok = not retreat.tower_at(view, px, py) or not dangerous(bot, px, py)
    local kill_time, die_time = targeting.duel(view, foe, allies_near, math.max(1, enemies_near), bot.tracker)
    -- Someone who is being shot at fights back unless the duel is clearly lost.
    local odds = kill_time <= die_time * style.aggression * (attacker and 1.3 or 1)
    if tower_ok and enemies_near <= allies_near and odds then
      bot.sieging = was_sieging
      -- Between the shots: stay at the edge of my range, where its shots reach me as late as mine reach it.
      local kite
      if style.kite then
        kite = { x = 0, y = 0 }
        kite.x, kite.y = orbwalk.kite_point(me, foe, me.attackRange + foe.radius - style.kite)
        if dangerous(bot, kite.x, kite.y) or not geo.walkable(bot.init.map, kite.x, kite.y, me.radius) then kite = nil end
      end
      bot.doing = "fight"
      return bot:attack(foe, kite)
    end
    if attacker and not odds then
      bot.doing = "leave fight"
      return fall_back(bot, 8)
    end
  end

  -- 6. Outnumbered.
  if enemies_near > allies_near then
    bot.doing = "outnumbered"
    return fall_back(bot, 8)
  end

  -- 7. A structure in reach.
  local structure, structure_d
  for _, t in ipairs(scene.enemy_towers) do
    if t.visible and t.vulnerable then
      local d = geo.dist(t.x, t.y, me.x, me.y)
      if d <= me.attackRange + t.radius + 8 and (not structure or d < structure_d) and engageable(bot, t) then
        structure, structure_d = t, d
      end
    end
  end
  if structure then
    bot.sieging = true
    bot.doing = "structure"
    return bot:attack(structure, nil)
  end

  -- 8. A last hit is coming up: this attack belongs to it. Meanwhile, keep position.
  if style.patience and not forecast:can_spare(view, reachable) then
    bot.sieging = was_sieging
    bot.doing = "wait for last hit"
    return bot:walk(hold.x, hold.y)
  end

  -- 9. A deny.
  if style.deny then
    local own = {}
    for _, d in ipairs(scene.ally_drones) do
      if targeting.in_reach(me, d, 2) then own[#own + 1] = d end
    end
    local deny = forecast:pick_deny(view, own)
    if deny then
      bot.sieging = was_sieging
      bot.doing = "deny"
      return bot:attack(deny, hold, true)
    end
  end

  -- 10. Drones to push, then the walk to the objective.
  local pushable = {}
  for _, d in ipairs(scene.enemy_drones) do
    if targeting.in_reach(me, d, 5) and engageable(bot, d) then pushable[#pushable + 1] = d end
  end
  local push = targeting.lowest(pushable)
  if push then
    bot.sieging = was_sieging
    bot.doing = "push"
    return bot:attack(push, hold)
  end
  if view.self.inBase and #bot.init.map.lanes > 1 then
    -- Take the lane exit before setting a long route. Bots crossing behind the Core can push each other
    -- against its collision footprint and stall with a move order still active.
    for _, base in ipairs(bot.init.map.bases) do
      if base.team == view.team then
        for _, point in ipairs(bot.line.pts) do
          if geo.dist(base.x, base.y, point.x, point.y) > base.r + 1 then
            bot.doing = "leave base"
            local x, y = formation_point(bot, geo.progress(bot.line, point.x, point.y))
            return bot:walk(x, y)
          end
        end
        break
      end
    end
  end
  if objective and engageable(bot, objective) then
    bot.doing = "walk to objective"
    return siege(bot, objective)
  end

  -- 11. Nothing to shoot at.
  bot.sieging = false
  bot.doing = "hold"
  bot:walk(hold.x, hold.y)
end

return lane
