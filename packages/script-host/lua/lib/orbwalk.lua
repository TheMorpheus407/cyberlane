-- Orbwalking: attack, then move, without giving away attack time.
--
-- A basic attack has no wind-up: it leaves in the tick in which the attack order is in force, the attack is
-- ready and the target is in range. Until the next one is ready the Operative may as well walk. What costs time
-- is the command window: a command sent now is applied `windowTicks` ticks later. So the attack order goes out
-- one window before the attack is ready (not when it is ready), and the move order goes out in the very next
-- window, without waiting for the view to show that the shot has left. That leaves one window of standing per
-- attack, which is the least the command pipeline allows.
--
-- local orbwalk = require("cyberlane.orbwalk")
-- local walker = orbwalk.new(init)                         -- once
-- walker:step(view, target, { move = { x = .., y = .. } })   -- every window
local cl = require("cyberlane")

local sqrt = math.sqrt

local O = {}
local Walker = {}
Walker.__index = Walker

--- orbwalk.new(init) -> walker
--- An orbwalker for one match. `init` is the table `on_start` receives.
function O.new(init)
  return setmetatable({ init = init, attack_window = -10, attack_target = nil, last_ready = 0, last_key = "", last_key_window = -10 }, Walker)
end

--- orbwalk.gap(me, target) -> metres
--- Distance from your centre to the target's edge minus your attack range: 0 or less means in range.
function O.gap(me, target)
  local dx, dy = target.x - me.x, target.y - me.y
  return sqrt(dx * dx + dy * dy) - target.radius - me.attackRange
end

--- orbwalk.ready(view) -> boolean
--- True if an attack order sent now would find the attack ready when it is applied.
function O.ready(view)
  return view.self.attackReadyIn <= require("cyberlane").init.windowTicks
end

--- orbwalk.stand_point(me, target [, slack]) -> x, y
--- Where to stand to attack a target: where you are if it is in range, else the nearest point from which it
--- is, `slack` metres inside the range (default 0.3).
function O.stand_point(me, target, slack)
  local reach = me.attackRange + target.radius - (slack or 0.3)
  local dx, dy = me.x - target.x, me.y - target.y
  local d = sqrt(dx * dx + dy * dy)
  if d <= reach or d < 1e-9 then return me.x, me.y end
  return target.x + dx / d * reach, target.y + dy / d * reach
end

--- orbwalk.kite_point(me, target, distance) -> x, y
--- The point at `distance` metres from the target's centre on the line from the target through you: where to
--- walk between attacks to keep that distance.
function O.kite_point(me, target, distance)
  local dx, dy = me.x - target.x, me.y - target.y
  local d = sqrt(dx * dx + dy * dy)
  if d < 1e-9 then return me.x + distance, me.y end
  return target.x + dx / d * distance, target.y + dy / d * distance
end

-- Sends a command unless the same one went out in the last two windows and is visibly still in force.
local function send(self, view, key, fn)
  local me = view.self
  if key == self.last_key and view.window - self.last_key_window <= 2 then return false end
  if key == self.last_key then
    local kind = string.sub(key, 1, 1)
    if kind == "m" and me.order == "move" then return false end
    if kind == "s" and me.order == "none" then return false end
  end
  self.last_key, self.last_key_window = key, view.window
  fn()
  return true
end

--- walker:move(view, x, y)
--- Walks to a point, without repeating a command that is already in force. Within 0.5 m of the point it
--- stops instead.
function Walker:move(view, x, y)
  local me = view.self
  local dx, dy = x - me.x, y - me.y
  if dx * dx + dy * dy < 0.25 then
    if me.order ~= "none" then send(self, view, "s", function() cl.stop() end) end
    return
  end
  -- Rounded: a goal that drifts by centimetres is the same goal.
  send(self, view, "m" .. math.floor(x + 0.5) .. ":" .. math.floor(y + 0.5), function() cl.move(x, y) end)
end

--- walker:step(view, target [, options]) -> "attack", "move" or "wait"
--- One window of orbwalking against a target (nil: only move). Sends the attack one window before it is
--- ready and the move in the window after. options.move = { x, y } is where to walk between attacks (default:
--- stay); options.deny = true attacks one of your own Drones; options.hold = true never walks toward the
--- target (the attack is ordered only if the target is in range); options.chase = false is the same for the
--- approach but still walks to options.move.
function Walker:step(view, target, options)
  options = options or {}
  local me = view.self
  local window = view.window
  local move = options.move
  if not me.alive or me.disabled then return "wait" end
  if me.casting then return "wait" end
  if target then
    local ready = me.attackReadyIn <= self.init.windowTicks
    -- The order of the last window is being applied right now. If the attack was ready and the target in
    -- range, the shot leaves in this very tick: move on without waiting to see it.
    local just_ordered = self.attack_window == window - 1 and self.attack_target == target.id
    local in_range = O.gap(me, target) <= 0
    if ready and not (just_ordered and self.fired_expected) then
      if in_range or not (options.hold or options.chase == false) then
        self.attack_window, self.attack_target = window, target.id
        self.fired_expected = in_range
        self.last_key = ""
        if options.deny then cl.deny(target) else cl.attack(target) end
        return "attack"
      end
    end
  end
  if move then
    self:move(view, move.x or move[1], move.y or move[2])
    return "move"
  end
  return "wait"
end

return O
