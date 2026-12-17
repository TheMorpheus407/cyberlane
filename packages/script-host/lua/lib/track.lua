-- Memory across windows: where units were, how fast they walk, who is dead, who shot at you. A view is a
-- snapshot of one moment; everything about change has to be remembered by the script, and this is the usual
-- way to do it. Nothing here knows more than the views it was shown.
--
-- local track = require("cyberlane.track")
-- local tracker = track.new(init)            -- once, in on_start
-- tracker:update(view)                       -- first thing in on_window
local geo = require("cyberlane.geometry")

local T = {}
local Tracker = {}
Tracker.__index = Tracker

--- track.new(init) -> tracker
--- A tracker for one match. `init` is the table `on_start` receives.
function T.new(init)
  return setmetatable({
    init = init,
    tick = 0,
    seen = {}, -- handle -> { x, y, tick, vx, vy }
    down = {}, -- seat -> tick until which that player is dead, from the public kill feed
    casts = {}, -- seat -> { Program id -> tick of the last cast you saw }
    attacker = nil, -- handle of the last enemy Operative that damaged you
    attacked_tick = -100000,
    hurt_tick = -100000,
  }, Tracker)
end

--- tracker:update(view)
--- Reads one window: positions and velocities of the units in sight, the kill feed, and damage you took.
--- Call it once per window before using anything else of the tracker.
function Tracker:update(view)
  local rate = self.init.tickRate
  local tick = view.tick
  self.tick = tick
  local seen = self.seen
  local entities = view.entities
  for i = 1, #entities do
    local e = entities[i]
    local kind = e.kind
    if kind == "operative" or kind == "drone" or kind == "neutral" then
      local last = seen[e.id]
      if last and tick > last.tick and tick - last.tick <= 2 * self.init.windowTicks then
        local dt = (tick - last.tick) / rate
        last.vx, last.vy = (e.x - last.x) / dt, (e.y - last.y) / dt
        last.x, last.y, last.tick = e.x, e.y, tick
      else
        seen[e.id] = { x = e.x, y = e.y, tick = tick, vx = 0, vy = 0 }
      end
    end
  end
  local respawn = self.init.balance.respawn
  local me = view.self.id
  local events = view.events
  for i = 1, #events do
    local ev = events[i]
    local type = ev.type
    if type == "kill" then
      -- The respawn delay follows from published numbers and the time of death.
      local minutes = math.floor(ev.tick / (60 * rate))
      local delay = math.min(respawn.maxSeconds, respawn.baseSeconds + respawn.perMinuteSeconds * minutes)
      self.down[ev.victimSeat] = ev.tick + math.floor(delay * rate + 0.5)
    elseif type == "cast" then
      -- Who cast what, and when: with the recharge time in the public build this is the enemy's cooldown.
      for k = 1, #view.players do
        local p = view.players[k]
        if p.entityId == ev.caster then
          local casts = self.casts[p.seat]
          if not casts then
            casts = {}
            self.casts[p.seat] = casts
          end
          casts[ev.program] = ev.tick
          break
        end
      end
    elseif type == "damage" and ev.target == me then
      self.hurt_tick = ev.tick
      if ev.attacker and (ev.sourceKind == "basicAttack" or ev.sourceKind == "program") then
        self.attacker = ev.attacker
        self.attacked_tick = ev.tick
      end
    end
  end
end

--- tracker:velocity(unit) -> vx, vy
--- Velocity of a unit in metres per second, measured over the last window; 0, 0 if it was not in sight then.
function Tracker:velocity(unit)
  local s = self.seen[type(unit) == "table" and unit.id or unit]
  if not s or self.tick - s.tick > 2 * self.init.windowTicks then return 0, 0 end
  return s.vx, s.vy
end

--- tracker:lead(unit, seconds) -> x, y
--- Where a unit will be after `seconds` if it keeps walking as it did. A unit that cannot walk stays put.
function Tracker:lead(unit, seconds)
  if unit.disabled or unit.rooted then return unit.x, unit.y end
  local vx, vy = self:velocity(unit)
  return unit.x + vx * seconds, unit.y + vy * seconds
end

--- tracker:aim(me, unit, speed [, delay]) -> x, y, seconds
--- Where to aim a shot of `speed` metres per second so that it meets a unit that keeps walking. `delay` is the
--- time before the shot leaves: the wind-up plus one command window. Returns the aim point and the time until
--- the hit; a target that cannot be caught is aimed at directly.
function Tracker:aim(me, unit, speed, delay)
  delay = delay or 0
  local vx, vy = 0, 0
  if not (unit.disabled or unit.rooted) then vx, vy = self:velocity(unit) end
  local tx, ty = unit.x + vx * delay, unit.y + vy * delay
  local x, y, t = geo.intercept(me.x, me.y, speed, tx, ty, vx, vy)
  if not x then return tx, ty, delay + geo.dist(me.x, me.y, tx, ty) / speed end
  return x, y, delay + t
end

--- tracker:last_seen(handle) -> { x, y, tick, vx, vy } or nil
--- Where a unit was when it was last in sight.
function Tracker:last_seen(handle)
  return self.seen[handle]
end

--- tracker:is_down(seat) -> boolean
--- True if the kill feed says that player is dead right now.
function Tracker:is_down(seat)
  return self.tick < (self.down[seat] or 0)
end

--- tracker:enemies_alive(view) -> number
--- Enemy Operatives that are alive right now, as far as the kill feed tells.
function Tracker:enemies_alive(view)
  local n = 0
  for i = 1, #view.players do
    local p = view.players[i]
    if p.team ~= view.team and not self:is_down(p.seat) then n = n + 1 end
  end
  return n
end

--- tracker:last_cast(seat, program_id) -> tick or nil
--- The tick at which you last saw that player cast that Program; nil if you never did.
function Tracker:last_cast(seat, program_id)
  local casts = self.casts[seat]
  return casts and casts[program_id] or nil
end

--- tracker:may_be_ready(seat, definition) -> boolean
--- False if that player's Program is known to be recharging: you saw it cast, it holds one charge, and less
--- than its recharge time has passed since. True otherwise: what you did not see, you cannot count on.
function Tracker:may_be_ready(seat, definition)
  local last = self:last_cast(seat, definition.id)
  if not last then return true end
  local charges = definition.root.charges
  if not charges or (charges.max or 1) > 1 then return true end
  for i = 1, #(charges.sources or {}) do
    local source = charges.sources[i]
    if source.block == "rch.time" then return self.tick - last >= source.seconds * self.init.tickRate end
  end
  return true
end

--- tracker:hurt_within(seconds) -> boolean
--- True if you took damage of any kind within the last `seconds`.
function Tracker:hurt_within(seconds)
  return self.tick - self.hurt_tick <= seconds * self.init.tickRate
end

--- tracker:attacked_within(seconds) -> handle or nil
--- The enemy Operative whose basic attack or Program damaged you within the last `seconds`, if you saw it.
function Tracker:attacked_within(seconds)
  if self.tick - self.attacked_tick <= seconds * self.init.tickRate then return self.attacker end
  return nil
end

return T
