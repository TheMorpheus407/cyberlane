-- Combos: casts in a fixed order on one target, each sent at the earliest moment at which it will work.
--
-- The classic is control first, then a skillshot into the held target. A skillshot at a walking target can be
-- dodged; at a target that is stunned or rooted it cannot, and the price of the build counts on exactly that.
-- The follow-up does not have to wait until the view shows the stun: when the control was cast is known, and
-- when it lands and how long it holds follow from its definition. So the second cast goes out as soon as it
-- would arrive inside the hold, usually in the window after the first.
--
-- local combo = require("cyberlane.combo")
-- local c = combo.new({ { program = "lock" }, { program = "lance", needs = "held" } })
-- if not c:active() then c:start(enemy) end      -- when you decide to go
-- c:step(view, tracker)                           -- every window while c:active()
local cl = require("cyberlane")
local geo = require("cyberlane.geometry")
local programs = require("cyberlane.programs")
local resources = require("cyberlane.resources")

local max, ceil, floor = math.max, math.ceil, math.floor

local C = {}
local Combo = {}
Combo.__index = Combo

--- combo.hold_ticks(unit) -> ticks
--- How long a unit in the view still cannot walk: the longest stun, root or knock-up on it; 0 if it can walk.
function C.hold_ticks(unit)
  local best = 0
  local fx = unit.effects
  for i = 1, #fx do
    local k = fx[i].kind
    if k == "stun" or k == "root" or k == "airborne" then best = max(best, fx[i].ticksLeft or 0) end
  end
  return best
end

--- combo.arrival_ticks(definition, me, target) -> ticks
--- Ticks from now until a cast of this Program, sent now, takes effect on a target: the command window, the
--- wind-up, any delay of the delivery and the flight of a shot over the present distance.
function C.arrival_ticks(definition, me, target)
  local init = cl.init
  local rate = init.tickRate
  local ticks = init.windowTicks + floor(programs.cast_time(definition) * rate + 0.5)
  local list = programs.deliveries(definition)
  for i = 1, #list do
    local d = list[i]
    if d.hostile then
      ticks = ticks + floor(d.delay * rate + 0.5)
      local speed = d.node.speed or 0
      if (d.shape == "line" or d.shape == "enemy") and speed > 0 then
        ticks = ticks + 1 + ceil(max(0, geo.between(me, target) - target.radius) / (speed / rate))
      end
      break
    end
  end
  return ticks
end

--- combo.cast_at(view, definition, target [, tracker]) -> ok, reason
--- Sends the cast of a Program at a unit in the way the Program needs it: on the unit, at the point where a
--- shot will meet it (led with the tracker if one is given and the unit can walk), at its position for a
--- ground area, or without an aim.
function C.cast_at(view, definition, target, tracker)
  local aim = programs.aim(definition)
  if aim == "enemy" or aim == "ally" then return cl.cast_target(definition.id, target) end
  if aim == "none" then return cl.cast(definition.id) end
  local me = view.self
  local line = programs.find(definition, "del.line")
  local init = cl.init
  local delay = programs.cast_time(definition) + init.windowTicks / init.tickRate
  local x, y = target.x, target.y
  if tracker and not (target.disabled or target.rooted) then
    if line and line.speed then
      x, y = tracker:aim(me, target, line.speed, delay)
    else
      local circle = programs.find(definition, "del.circle")
      x, y = tracker:lead(target, delay + (circle and circle.delay or 0))
    end
  end
  return cl.cast_point(definition.id, x, y)
end

--- combo.new(steps) -> combo
--- A combo of casts in order. Each step is a table: program (an id of your build), needs ("held": send it only
--- so that it arrives while the target cannot walk), confirm (true: count only a hold the view shows, not the
--- one the cast before promises; for follow-ups to a skillshot, which may miss), and optional range (metres
--- within which the step is cast; default: the Program's own cast range).
function C.new(steps)
  return setmetatable({ steps = steps, index = 0, target = nil, started = 0, hold_from = nil, hold_until = nil, sent_tick = -1000 }, Combo)
end

--- combo:start(target [, from])
--- Begins the combo on a unit (or its handle), at its first step or at step `from`: a combo of control and
--- follow-up can start at the follow-up when somebody else already holds the target.
function Combo:start(target, from)
  self.index = from or 1
  self.target = type(target) == "table" and target.id or target
  self.started = cl.tick()
  self.hold_from, self.hold_until = nil, nil
  self.sent_tick = -1000
  self.sent_index = nil
  self.busy_until = 0
end

--- combo:active() -> boolean
--- True while the combo is running: steps are left, or the last cast is still waiting for the two windows in
--- which the rules core could refuse it.
function Combo:active()
  return self.index >= 1
end

--- combo:stop()
--- Ends the combo at once: no further cast goes out, and nothing is remembered of the target.
function Combo:stop()
  self.index = 0
  self.target = nil
end

local function own_definition(view, id)
  local list = view.self.build.programs
  for i = 1, #list do
    if list[i].id == id then return list[i] end
  end
  return nil
end

--- combo:step(view [, tracker]) -> "cast", "wait", "done" or "failed", reason
--- One window of the combo: sends the next cast if its moment has come, and never while the wind-up of the
--- cast before would still be running. A cast the rules core refuses is sent again. "failed" ends the combo:
--- the target left the view, a Program is missing, the hold ran out, or four seconds have passed since the start.
function Combo:step(view, tracker)
  if not self:active() then return "done" end
  local init = cl.init
  local me = view.self
  local target = cl.unit(self.target)
  if not target or not me.alive then
    self:stop()
    return "failed", "target lost"
  end
  if view.tick - self.started > 4 * init.tickRate then
    self:stop()
    return "failed", "timeout"
  end
  -- A cast the rules core refused (out of range by then, say) is tried again.
  local events = view.events
  for i = 1, #events do
    local ev = events[i]
    if ev.type == "rejected" and ev.command == "cast" and ev.tick >= self.sent_tick and self.sent_index and self.index > self.sent_index then
      self.index = self.sent_index
      self.busy_until = view.tick
    end
  end
  if self.index > #self.steps then
    -- Every cast is out. The answer to the last one arrives within two windows.
    if view.tick > self.sent_tick + 2 * init.windowTicks then
      self:stop()
      return "done"
    end
    return "wait", "confirm"
  end
  local step = self.steps[self.index]
  local def = own_definition(view, step.program)
  if not def then
    self:stop()
    return "failed", "no such Program"
  end
  -- One cast per window, and never one that would be applied while the wind-up of the last is still running:
  -- the rules core refuses a cast from a busy Operative.
  if view.tick - self.sent_tick < init.windowTicks then return "wait", "window" end
  if view.tick < (self.busy_until or 0) then return "wait", "wind-up" end
  if not resources.ready(view, step.program) then return "wait", "not ready" end
  local range = step.range or programs.cast_range(def)
  if programs.aim(def) ~= "none" and geo.gap(me, target) > range then return "wait", "range" end
  if step.needs == "held" then
    local arrival = view.tick + C.arrival_ticks(def, me, target)
    -- What the view shows, or what the cast before promises. A step with confirm = true trusts only the view:
    -- the right choice after a skillshot, which may have missed.
    local from, to = view.tick, view.tick + C.hold_ticks(target)
    if self.hold_until and self.hold_until > to and not step.confirm then from, to = self.hold_from, self.hold_until end
    if arrival < from then return "wait", "too early" end
    if arrival > to then
      -- Worth waiting while the hold the opener promised may still show up.
      if not self.hold_until or view.tick > self.hold_until then
        self:stop()
        return "failed", "not held"
      end
      return "wait", "not held yet"
    end
  end
  local ok, reason = C.cast_at(view, def, target, step.needs ~= "held" and tracker or nil)
  if not ok then return "wait", reason end
  self.sent_tick = view.tick
  self.sent_index = self.index
  -- The next cast may be sent once it would be applied after this one's wind-up.
  self.busy_until = view.tick + floor(programs.cast_time(def) * init.tickRate + 0.5)
  -- If this cast controls, remember when the hold begins and ends for the steps that follow.
  local hold = programs.control(def).hold
  if hold > 0 then
    local lands = view.tick + C.arrival_ticks(def, me, target)
    self.hold_from, self.hold_until = lands, lands + floor(hold * init.tickRate + 0.5)
  end
  self.index = self.index + 1
  if self.index > #self.steps then return "cast", "last" end
  return "cast"
end

return C
