-- Dodging: will this hit me, where do I go to make it miss, and is it worth going.
--
-- What can be dodged is what the view shows coming: shots of Programs in flight (entities with a velocity),
-- wind-ups of enemies in sight (the caster's `casting` with its aim point; what the Program does is in the
-- caster's public build), announced ground hits (telegraphs) and zones that are already there. A cast on a unit
-- and a homing shot cannot be walked out of; a shot fired in the fog is seen only once it enters your vision.
--
-- Time is counted in ticks from the view. A command sent now takes effect one command window later: for
-- `windowTicks` ticks you keep doing what you were doing, then you walk. The functions below replay exactly
-- that against the path of each threat, tick by tick, with the same tests the rules core applies (a shot is a
-- swept circle; areas include a unit whose body touches them).
--
-- local dodge = require("cyberlane.dodge")
-- local dodger = dodge.new(init)               -- once
-- local x, y, threat = dodger:react(view)      -- every window; move to x, y if it is not nil
local geo = require("cyberlane.geometry")
local programs = require("cyberlane.programs")

local sqrt, abs, max, min, floor, huge = math.sqrt, math.abs, math.max, math.min, math.floor, math.huge
local cos, rad = math.cos, math.rad

local D = {}

--- dodge.MARGIN
--- Metres kept between your edge and the edge of a threat when an escape is planned (default 0.1).
D.MARGIN = 0.1

--- dodge.HORIZON
--- Ticks looked ahead (default 90, three seconds).
D.HORIZON = 90

--- dodge.ZONE_SHARE
--- Share of your Integrity and shield that leaving a zone must save before dodge.worth calls it worth leaving.
D.ZONE_SHARE = 1

-- ---- where I will be -------------------------------------------------------------------------------------------

-- Walks `metres` along a list of waypoints (flat x, y pairs, starting at index i) from (x, y).
local function along(x, y, route, i, metres)
  while metres > 0 and i < #route do
    local wx, wy = route[i], route[i + 1]
    local dx, dy = wx - x, wy - y
    local d = sqrt(dx * dx + dy * dy)
    if d <= metres then
      x, y, metres, i = wx, wy, metres - d, i + 2
    else
      return x + dx / d * metres, y + dy / d * metres, i
    end
  end
  return x, y, i
end

--- dodge.positions(view, plan [, horizon [, delay]]) -> xs, ys
--- Your position for every tick from now (index 0) to the horizon. `plan` is nil (you keep your course: the
--- rest of your route, then you stand) or { x, y } (a move command to that point, sent now). Until the command
--- window has passed, and while a wind-up or a stun holds you, the old course applies. `delay` is the number of
--- ticks until the command takes effect (default: one command window; less for a command sent earlier).
function D.positions(view, plan, horizon, delay)
  local me = view.self
  local init = require("cyberlane").init
  horizon = horizon or D.HORIZON
  local step = me.moveSpeed / init.tickRate
  local x, y = me.x, me.y
  local xs, ys = { [0] = x }, { [0] = y }
  -- Ticks during which nothing new can start.
  delay = delay or init.windowTicks
  local held = 0
  if me.casting and me.casting.kind == "windup" then held = me.casting.ticksLeft end
  if me.disabled or me.rooted then
    held = horizon
    for i = 1, #me.effects do
      local fx = me.effects[i]
      if (fx.kind == "stun" or fx.kind == "airborne" or fx.kind == "root") and fx.ticksLeft then held = min(held, fx.ticksLeft) end
    end
  end
  local route, ri = me.route, 1
  local moving = me.moving and #route >= 2
  local goal = plan and { plan.x or plan[1], plan.y or plan[2] } or nil
  for k = 1, horizon do
    -- Position at tick k is the state after the step of tick k - 1.
    local t = k - 1
    if t >= held then
      if goal and t >= delay then
        x, y = along(x, y, goal, 1, step)
      elseif moving then
        x, y, ri = along(x, y, route, ri, step)
      end
    end
    xs[k], ys[k] = x, y
  end
  return xs, ys
end

-- ---- threats ---------------------------------------------------------------------------------------------------

local function unit_dir(dx, dy)
  local d = sqrt(dx * dx + dy * dy)
  if d < 1e-9 then return nil end
  return dx / d, dy / d, d
end

local function program_of(view, seat, id)
  local p = view.players[seat + 1]
  if not p then return nil end
  local list = p.build.programs
  for i = 1, #list do
    if list[i].id == id then return list[i] end
  end
  return nil
end

local function seat_of(view, handle)
  if not handle then return nil end
  for i = 1, #view.players do
    if view.players[i].entityId == handle then return view.players[i].seat end
  end
  return nil
end

-- The block of a definition that a threat in the view comes from: the first hostile block of that id, and for
-- a shot the one whose width fits the shot.
local function carrier(def, block, half)
  local found
  programs.walk(def, function(node)
    if node.block == block and node.side ~= "ally" then
      if not found then found = node end
      if half and node.width and abs(node.width / 2 - half) < 1e-6 and (not found.width or abs(found.width / 2 - half) >= 1e-6) then found = node end
    end
  end)
  return found
end

-- True if a hit of this block does something to an Operative: it touches the class, and something hostile
-- lies below it (directly, or in a zone it leaves behind).
local function harms_operatives(node)
  if not programs.touches(node, "operative") then return false end
  local fx = programs.effect(node, nil, nil, "operative")
  return fx.blocks > 0 or (fx.zone ~= nil and fx.zone.blocks > 0)
end

-- True if a hit of this block leaves a zone behind that does something to an Operative; and, second, whether
-- that zone is all it does to one.
local function leaves_zone(node)
  if not node then return false end
  local fx = programs.effect(node, nil, nil, "operative")
  local leaves = fx.zone ~= nil and fx.zone.blocks > 0
  return leaves, leaves and fx.blocks == 0
end

--- dodge.threats(view [, legacy]) -> list
--- Everything hostile the view shows coming that can do something to you. Each threat is a table with kind
--- ("shot", "windup", "telegraph", "zone"), shape ("strip", "rect", "cone", "circle"), its geometry in metres
--- and ticks (see the source for the fields of each shape), source (handle of the caster if known), program
--- (its id if known), def (the Program's definition if the caster's build is known) and node (the block of
--- that definition the threat comes from). What a known definition says cannot touch an Operative is left out:
--- a zone, a shot or an announced hit whose `affects` does not name Operatives, or that carries nothing hostile
--- for them (a wave clear on Drones only, say). `legacy` = true lists those too, as the library did before it
--- read the classes; it exists to measure the difference.
function D.threats(view, legacy)
  local init = require("cyberlane").init
  local rate = init.tickRate
  local team = view.team
  local out = {}
  local entities = view.entities
  for i = 1, #entities do
    local e = entities[i]
    if e.team ~= team then
      if e.kind == "projectile" and e.subtype == "program" then
        local ux, uy, speed = unit_dir(e.vx, e.vy)
        local seat = seat_of(view, e.sourceId)
        local def = seat and e.program and program_of(view, seat, e.program) or nil
        local node = def and not legacy and carrier(def, "del.line", e.radius) or nil
        if ux and e.rangeLeft > 0 and (not node or harms_operatives(node)) then
          out[#out + 1] = {
            kind = "shot", shape = "strip", x = e.x, y = e.y, ux = ux, uy = uy, half = e.radius, speed = speed / rate,
            left = e.rangeLeft, start = 0, source = e.sourceId, program = e.program, def = def, seat = seat, node = node,
          }
        end
      elseif e.kind == "operative" and e.casting and e.casting.kind == "windup" then
        local def = program_of(view, e.seat, e.casting.program)
        if def then
          local ax, ay = e.casting.x, e.casting.y
          local ux, uy, aim_d
          if ax then ux, uy, aim_d = unit_dir(ax - e.x, ay - e.y) end
          local list = programs.deliveries(def)
          for k = 1, #list do
            local d = list[k]
            local n = d.node
            if d.hostile and (legacy or harms_operatives(n)) then
              -- The effect resolves in the step in which the wind-up ends; you are tested where you stand after
              -- that step's movement.
              local at = e.casting.ticksLeft + 1 + floor(d.delay * rate + 0.5)
              local t = { kind = "windup", source = e.id, program = def.id, def = def, seat = e.seat, node = not legacy and n or nil }
              if d.shape == "nova" then
                t.shape, t.x, t.y, t.radius, t.at = "circle", e.x, e.y, n.radius, at
              elseif d.shape == "circle" and ax then
                local reach = min(aim_d or 0, n.range or 0)
                t.shape, t.x, t.y, t.radius, t.at = "circle", e.x + (ux or 0) * reach, e.y + (uy or 0) * reach, n.radius, at
              elseif d.shape == "line" and ux then
                -- The shot is created in that step and flies from the next one on.
                t.shape, t.x, t.y, t.ux, t.uy, t.half, t.speed, t.left, t.start = "strip", e.x, e.y, ux, uy, n.width / 2, n.speed / rate, n.range, at
              elseif d.shape == "line_area" and ux then
                t.shape, t.x, t.y, t.ux, t.uy, t.half, t.length, t.at = "rect", e.x, e.y, ux, uy, n.width / 2, n.range, at
              elseif d.shape == "cone" and ux then
                t.shape, t.x, t.y, t.ux, t.uy, t.range, t.cos, t.at = "cone", e.x, e.y, ux, uy, n.range, cos(rad((n.angle or 60) / 2)), at
              end
              if t.shape == "circle" and not legacy then t.leaves_zone, t.zone_only = leaves_zone(n) end
              if t.shape then out[#out + 1] = t end
            end
          end
        end
      end
    end
  end
  local zones = view.zones
  for i = 1, #zones do
    local z = zones[i]
    if z.team ~= team and z.kind ~= "trap" then
      local seat = seat_of(view, z.sourceId)
      local def = seat and z.program and program_of(view, seat, z.program) or nil
      local hostile = true
      local node
      if def and z.kind == "zone" then
        local any = programs.find(def, "wld.zone")
        if any and any.side == "ally" then hostile = false end
        if not legacy then node = carrier(def, "wld.zone") end
      elseif def and not legacy then
        node = carrier(def, "del.circle")
      end
      -- A zone or an announced hit that cannot do anything to an Operative is none of your business.
      if node and not harms_operatives(node) then hostile = false end
      if hostile then
        if z.kind == "telegraph" then
          out[#out + 1] = { kind = "telegraph", shape = "circle", x = z.x, y = z.y, radius = z.radius, at = (z.ticksLeft or 0) + 1, source = z.sourceId, program = z.program, def = def, seat = seat, node = node }
          out[#out].leaves_zone, out[#out].zone_only = leaves_zone(node)
        else
          out[#out + 1] = { kind = "zone", shape = "circle", x = z.x, y = z.y, radius = z.radius, from = 1, to = z.ticksLeft or D.HORIZON, source = z.sourceId, program = z.program, def = def, seat = seat, node = node }
        end
      end
    end
  end
  if legacy then
    for i = 1, #out do out[i].legacy = true end
  end
  return out
end

-- True if a body of radius r at (px, py) is touched by the area of a threat.
local function inside(t, px, py, r)
  local shape = t.shape
  if shape == "circle" then
    local dx, dy = px - t.x, py - t.y
    local reach = t.radius + r
    return dx * dx + dy * dy <= reach * reach
  elseif shape == "rect" then
    local rx, ry = px - t.x, py - t.y
    local a = rx * t.ux + ry * t.uy
    local c = abs(rx * t.uy - ry * t.ux)
    return a >= -r and a <= t.length + r and c <= t.half + r
  elseif shape == "cone" then
    local rx, ry = px - t.x, py - t.y
    local d = sqrt(rx * rx + ry * ry)
    if d > t.range + r then return false end
    return d < 1e-6 or (rx * t.ux + ry * t.uy) / d >= t.cos
  end
  return false
end

--- dodge.hit_tick(threat, xs, ys, radius) -> tick or nil
--- The first tick at which a body of `radius` that follows the positions xs, ys (from dodge.positions) is hit
--- by the threat; nil if it is never hit.
function D.hit_tick(threat, xs, ys, radius)
  local horizon = #xs
  if threat.shape == "strip" then
    -- A swept circle: in every step the shot covers one segment of its path, and a unit is hit if its centre is
    -- within the two radii of that segment at the end of the same step.
    local reach = threat.half + radius
    local reach2 = reach * reach
    local ox, oy, ux, uy, s = threat.x, threat.y, threat.ux, threat.uy, threat.speed
    local left = threat.left
    local j = threat.start
    local done = 0
    while done < left and j + 1 <= horizon do
      local seg = min(s, left - done)
      local ax, ay = ox + ux * done, oy + uy * done
      local px, py = xs[j + 1], ys[j + 1]
      local t = ((px - ax) * ux + (py - ay) * uy)
      if t < 0 then t = 0 elseif t > seg then t = seg end
      local dx, dy = ax + ux * t - px, ay + uy * t - py
      if dx * dx + dy * dy <= reach2 then return j + 1 end
      done = done + seg
      j = j + 1
    end
    return nil
  end
  if threat.at then
    local k = min(threat.at, horizon)
    if inside(threat, xs[k], ys[k], radius) then return k end
    return nil
  end
  -- A zone that is there: it pulses for as long as it lasts.
  for k = threat.from, min(threat.to, horizon) do
    if inside(threat, xs[k], ys[k], radius) then return k end
  end
  return nil
end

--- dodge.will_hit(view, threat [, plan]) -> tick or nil
--- The tick at which the threat hits you if you keep your course (plan nil) or if you send a move to
--- plan = { x, y } now; nil if it misses.
function D.will_hit(view, threat, plan)
  local xs, ys = D.positions(view, plan)
  return D.hit_tick(threat, xs, ys, view.self.radius)
end

-- ---- where to go -----------------------------------------------------------------------------------------------

local DIRECTIONS = {}
for i = 0, 15 do
  local a = i * math.pi / 8
  DIRECTIONS[i + 1] = { math.cos(a), math.sin(a) }
end
local STOPS = { 0.4, 0.7, 1, 1.3, 1.6, 2, 2.5, 3, 3.5, 4, 5, 6, 8 }

-- True if a walk is hit by one of the threats. `soft` marks the threats that no walk can avoid at once: a zone
-- you already stand in, or an announced zone that lands before you can be out. For those a walk is good if it
-- ends outside; how soon it gets there is what the nearest way out takes care of.
local function any_hit(threats, xs, ys, radius, soft)
  for i = 1, #threats do
    local t = threats[i]
    if soft and soft[t] then
      local n = #xs
      if inside(t, xs[n], ys[n], radius) then return true end
    elseif D.hit_tick(t, xs, ys, radius) then
      return true
    end
  end
  return false
end

-- The zones among the threats in which a body at (x, y) stands right now.
local function standing_in(threats, x, y, radius)
  local soft
  for i = 1, #threats do
    local t = threats[i]
    if t.kind == "zone" and not t.legacy and inside(t, x, y, radius) then
      soft = soft or {}
      soft[t] = true
    end
  end
  return soft
end

--- dodge.escape(view, threats [, options]) -> x, y, metres or nil
--- The nearest point you can walk to, starting one command window from now, such that none of the threats hits
--- you on the way or there; nil if no direction gets you out in time. Directions tried: sixteen around the
--- compass, and for every shot the two sides of its path, also leaning with its flight as far as that helps.
--- options.toward = { x, y } breaks ties in favour of the point nearer to it; options.blocked(x, y) may refuse
--- points (inside an enemy tower's range, for example). A zone you already stand in cannot be avoided, only
--- left: for it the nearest point outside counts, whatever it deals on the way.
function D.escape(view, threats, options, soft)
  options = options or {}
  local me = view.self
  soft = soft or standing_in(threats, me.x, me.y, me.radius)
  local init = require("cyberlane").init
  local map = init.map
  local r = me.radius + D.MARGIN
  local step = me.moveSpeed / init.tickRate
  if step <= 0 or me.rooted then return nil end
  -- The directions that are usually best come first, so that the rest only has to beat them.
  local dirs = {}
  for i = 1, #threats do
    local t = threats[i]
    if t.shape == "strip" then
      -- Straight to the side, and to the side leaning forward: walking with the shot delays its arrival, and the
      -- best lean has the cosine walking speed over shot speed.
      local lean = t.speed > step and step / t.speed or 0
      local side = sqrt(1 - lean * lean)
      dirs[#dirs + 1] = { -t.uy, t.ux }
      dirs[#dirs + 1] = { t.uy, -t.ux }
      dirs[#dirs + 1] = { t.ux * lean - t.uy * side, t.uy * lean + t.ux * side }
      dirs[#dirs + 1] = { t.ux * lean + t.uy * side, t.uy * lean - t.ux * side }
    elseif t.shape == "circle" then
      local ux, uy = unit_dir(me.x - t.x, me.y - t.y)
      if ux then dirs[#dirs + 1] = { ux, uy } end
    end
  end
  for i = 1, #DIRECTIONS do dirs[#dirs + 1] = DIRECTIONS[i] end
  -- How far ahead a walk has to be replayed: until every shot has flown out and every area has landed, and
  -- until the walk itself has ended (a zone that is left stays left).
  local need = 0
  for i = 1, #threats do
    local t = threats[i]
    if t.shape == "strip" then
      need = max(need, t.start + math.ceil(t.left / t.speed) + 1)
    elseif t.at then
      need = max(need, t.at)
    end
  end
  local delay = init.windowTicks
  local function clear(x, y, d, radius)
    local horizon = min(D.HORIZON, max(need, delay + math.ceil(d / step) + 2))
    local xs, ys = D.positions(view, { x, y }, horizon)
    return not any_hit(threats, xs, ys, radius, soft)
  end
  local function allowed(x, y)
    return geo.walkable(map, x, y, me.radius) and not (options.blocked and options.blocked(x, y))
  end
  local best_x, best_y, best_d, best_tie
  -- First with the safety margin; if nothing gets out with room to spare, without it: a close shave still
  -- beats a hit.
  for attempt = 1, 2 do
    for i = 1, #dirs do
      local ux, uy = dirs[i][1], dirs[i][2]
      -- The furthest stop the ground allows in this direction. If even running that far is hit, no shorter
      -- walk in this direction gets out.
      local far = 0
      for s = 1, #STOPS do
        if not allowed(me.x + ux * STOPS[s], me.y + uy * STOPS[s]) then break end
        far = s
      end
      if far > 0 and clear(me.x + ux * STOPS[far], me.y + uy * STOPS[far], STOPS[far], r) then
        for s = 1, far do
          local d = STOPS[s]
          if best_d and d > best_d then break end
          local x, y = me.x + ux * d, me.y + uy * d
          if s == far or clear(x, y, d, r) then
            local tie = options.toward and geo.dist2(x, y, options.toward.x or options.toward[1], options.toward.y or options.toward[2]) or 0
            if not best_d or d < best_d or (d == best_d and tie < best_tie) then
              best_x, best_y, best_d, best_tie = x, y, d, tie
            end
            break
          end
        end
      end
    end
    if best_d then return best_x, best_y, best_d end
    r = me.radius
  end
  return nil
end

-- ---- is it worth it --------------------------------------------------------------------------------------------

--- dodge.value(view, threat) -> number
--- What being hit would cost you, in points of Integrity: the damage that the block the threat comes from
--- deals to an Operative, against your defences, plus 150 for every second it would hold you (stun, root,
--- knock-up) and a share for a slow. For a zone that is already there it is what leaving now would save: the
--- pulses that fall after the moment you can be out, so a zone about to end, or one you cannot leave before
--- its last pulse, is worth nothing. A threat whose Program is not known (its owner is out of sight) counts
--- as 80.
function D.value(view, threat)
  local def = threat.def
  if not def then return 80 end
  local init = require("cyberlane").init
  local me = view.self
  local caster = threat.seat and view.players[threat.seat + 1]
  local stats = caster and programs.stats(caster, init.balance) or nil
  local node = threat.node
  if not node or threat.legacy then
    -- The reading from before the library looked at classes (dodge.threats with `legacy`): the whole Program,
    -- whatever it touches.
    local value = programs.damage(def, stats, me)
    local c = programs.control(def)
    value = value + 150 * c.hold + 60 * c.slow * c.slowSeconds
    if c.knockback > 0 or c.pull > 0 then value = value + 40 end
    return value
  end
  local fx = programs.effect(node, stats, me, "operative")
  local function control(c)
    local v = 150 * c.hold + 60 * c.slow * c.slowSeconds
    if c.knockback > 0 or c.pull > 0 then v = v + 40 end
    return v
  end
  if threat.kind == "zone" then
    -- A zone that is there: what leaving saves is the pulses that fall after the moment you can be out of it.
    -- It pulses when it appears and then every interval, until its time is up.
    local rate = init.tickRate
    local interval = max(1, floor((fx.interval or 0.5) * rate + 0.5))
    local life = floor((fx.seconds or 3) * rate + 0.5)
    local left = threat.to
    local age = max(0, life - left)
    local step = me.moveSpeed / rate
    local inside = threat.radius + me.radius - geo.dist(me.x, me.y, threat.x, threat.y)
    local out_at = age
    if inside > 0 and step > 0 then out_at = age + init.windowTicks + math.ceil(inside / step) end
    local saved = max(0, math.ceil(life / interval) - math.ceil(min(life, out_at) / interval))
    if saved == 0 then return 0 end
    -- Not in it: what walking in would cost. Whoever walks in does not stay for all of it; half of what is
    -- left is the estimate the library has always used for a zone.
    if inside <= 0 then saved = saved / 2 end
    return saved * fx.damage + control(fx)
  end
  if threat.zone_only and fx.zone then
    -- An announced hit that does nothing itself and leaves a zone: weighed like the zone it will be. Its first
    -- pulse lands with it; leaving now saves the others.
    local pulses = math.ceil((fx.zone.seconds or 3) / max(0.05, fx.zone.interval or 0.5))
    if pulses <= 1 then return 0 end
    return (pulses - 1) * fx.zone.damage + control(fx.zone)
  end
  -- A shot, a wind-up or an announced hit: the hit itself, and the first pulse of a zone it leaves behind (the
  -- zone that is then there is weighed on its own, window by window).
  local value = fx.damage + control(fx)
  if fx.zone then value = value + fx.zone.damage + control(fx.zone) end
  return value
end

--- dodge.worth(view, threat, value [, options]) -> boolean
--- The default answer to "dodge or take it": dodge if the hit would kill you or cost at least
--- options.min_value (default 20) points; while you channel (an Uplink, say), only if it costs more than
--- options.channel_value (default a quarter of your Integrity), because any move ends the channel. A threat
--- that costs nothing is never worth a step, whatever min_value says. options.attack_cost = k raises the
--- threshold to what k of your own basic attacks deal (see the source): a script that sidesteps every small
--- shot can be kept from attacking by a stream of them.
function D.worth(view, threat, value, options)
  options = options or {}
  local me = view.self
  if value <= 0 and not options.legacy then return false end
  -- A zone that lies on you (or is announced where you stand) takes your place, and giving the place up costs
  -- what you would have done from it: leaving is only worth it if what it saves is a real share of what you
  -- have left (options.zone_share, default dodge.ZONE_SHARE of your Integrity and shield). Not walking into a
  -- zone costs far less, so for a zone you are not in the ordinary threshold applies.
  if (threat.kind == "zone" or threat.zone_only) and not threat.legacy and value < (options.zone_share or D.ZONE_SHARE) * (me.integrity + me.shield) and inside(threat, me.x, me.y, me.radius) then return false end
  if value >= me.integrity + me.shield then return true end
  if me.casting and me.casting.kind == "channel" then return value >= (options.channel_value or me.integrity * 0.25) end
  -- A step aside is paid for with the attacks that are not made while it is taken. With options.attack_cost the
  -- hit has to cost more than that many of your own basic attacks deal, or it is taken (0 or nil: off).
  local least = options.min_value or 20
  if options.attack_cost and options.attack_cost > 0 and not threat.legacy then least = max(least, options.attack_cost * (me.attackDamage or 0)) end
  return value >= least
end

-- ---- the whole decision ----------------------------------------------------------------------------------------

local Dodger = {}
Dodger.__index = Dodger

--- dodge.new(init [, options]) -> dodger
--- Keeps a dodge going over the windows it takes. options: min_value and channel_value as in dodge.worth,
--- worth = function(view, threat, value) to decide yourself, toward and blocked as in dodge.escape, and
--- legacy = true for the dodger as it was before it read which classes a threat touches (dodge.threats).
function D.new(init, options)
  return setmetatable({ init = init, options = options or {}, goal = nil, threats = {}, serious = {}, values = {} }, Dodger)
end


-- What a threat would cost, remembered for a second per caster, Program and kind of threat: reading a
-- definition is not free. A zone that is there is weighed again every window, because what leaving saves
-- shrinks with every pulse that has passed.
local function value_of(self, view, threat)
  if threat.kind == "zone" and threat.node then return D.value(view, threat) end
  local key = (threat.seat or -1) .. ":" .. (threat.program or "?") .. ":" .. threat.kind
  local cached = self.values[key]
  if cached and view.tick - cached.tick < self.init.tickRate then return cached.value end
  local value = D.value(view, threat)
  self.values[key] = { value = value, tick = view.tick }
  return value
end

local function react(self, view)
  local me = view.self
  self.threats = {}
  self.serious = {}
  if not me.alive then
    self.goal = nil
    return nil, "clear"
  end
  local threats = D.threats(view, self.options.legacy)
  self.threats = threats
  if #threats == 0 then
    self.goal = nil
    return nil, "clear"
  end
  -- Only what is worth a step aside counts from here on: a script that takes a scratch on purpose must not be
  -- kept from its other orders by that scratch either.
  local serious = {}
  local decide = self.options.worth
  for i = 1, #threats do
    local t = threats[i]
    local value = value_of(self, view, t)
    t.value = value
    if (decide and decide(view, t, value)) or (not decide and D.worth(view, t, value, self.options)) then serious[#serious + 1] = t end
  end
  self.serious = serious
  local window = self.init.windowTicks
  -- An escape of an earlier window is the present course while its move is still on its way (the view shows
  -- a command two windows after it was sent) or while the route in the view leads to it. After that the
  -- Operative has arrived, or somebody gave another order.
  local goal = self.goal
  if goal and view.tick >= self.goal_tick + 2 * window then
    local route = me.route
    local n = #route
    if not (n >= 2 and geo.dist2(route[n - 1], route[n], goal[1], goal[2]) < 0.25) then
      goal = nil
      self.goal = nil
    end
  end
  local xs, ys
  if goal then
    xs, ys = D.positions(view, goal, nil, max(0, self.goal_tick + window - view.tick))
  else
    xs, ys = D.positions(view, nil)
  end
  self.xs, self.ys = xs, ys
  local radius = me.radius
  local urgent, urgent_tick
  for i = 1, #serious do
    local k = D.hit_tick(serious[i], xs, ys, radius)
    if k and (not urgent_tick or k < urgent_tick) then urgent, urgent_tick = serious[i], k end
  end
  if not urgent then
    -- Nothing serious is coming. Say so if something is coming at all.
    if #serious < #threats and any_hit(threats, xs, ys, radius) then return nil, "not worth" end
    return nil, "clear"
  end
  if me.disabled or me.rooted then return nil, "held" end
  -- The way out has to avoid everything serious that is coming, not only what would hit on the present course.
  local x, y = D.escape(view, serious, self.options)
  if not x then
    -- An announced hit that leaves a zone and lands before you can be out: its first pulse is lost, the rest
    -- is not. Walk out as from a zone that is already there.
    local soft = standing_in(serious, me.x, me.y, radius)
    local any = false
    for i = 1, #serious do
      local t = serious[i]
      if t.leaves_zone and t.shape == "circle" and inside(t, me.x, me.y, radius) then
        soft = soft or {}
        soft[t] = true
        any = true
      end
    end
    if any then x, y = D.escape(view, serious, self.options, soft) end
  end
  if not x then
    self.goal = nil
    return nil, "cannot"
  end
  self.goal = { x, y }
  self.goal_tick = view.tick
  return x, y, urgent
end

--- dodger:react(view) -> x, y, threat or nil, reason
--- Call once per window. If something will hit you on your present course and it is worth and possible to
--- leave, returns the point to move to and the most urgent threat: send that move. In the windows after, the
--- move is your course and `react` answers nil as long as the course is safe; it does not hold you at the
--- point. A script that gives other orders asks `blocks` and `blocks_stop` before it sends them, or it walks
--- straight back into what it just left. Without a point, the second value says why: "clear", "cannot" (no way
--- out in time), "not worth", "held" (you cannot move). The answer of the last call stays readable as
--- dodger.reason ("dodging" when it returned a point). dodger.threats is everything it saw (each with its
--- `value`), dodger.serious the part that is worth dodging: a script with a dash can use them where walking
--- says "cannot".
function Dodger:react(view)
  local x, y, threat = react(self, view)
  self.reason = x and "dodging" or y
  return x, y, threat
end

--- dodger:blocks(view, x, y) -> boolean
--- True if walking to x, y now would get you hit by something that this window's `react` found worth dodging.
--- For a script that also moves for other reasons: check a destination before sending it.
function Dodger:blocks(view, x, y)
  local serious = self.serious
  if #serious == 0 then return false end
  local xs, ys = D.positions(view, { x, y })
  local me = view.self
  -- Out of a zone you stand in, any walk that ends outside is a good walk.
  return any_hit(serious, xs, ys, me.radius, standing_in(serious, me.x, me.y, me.radius))
end

--- dodger:blocks_stop(view) -> boolean
--- True if an order that makes you stand (an attack on a target in range, a stop), sent now, would get you hit
--- by something that this window's `react` found worth dodging: you would stop where the present course has
--- taken you one command window from now.
function Dodger:blocks_stop(view)
  local serious = self.serious
  if #serious == 0 or not self.xs then return false end
  local k = self.init.windowTicks
  local xs, ys = D.positions(view, { self.xs[k], self.ys[k] })
  return any_hit(serious, xs, ys, view.self.radius)
end

return D
