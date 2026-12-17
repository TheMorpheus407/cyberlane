-- Last hits and denies. A last hit pays only the killing blow, so the question is never "is this Drone low"
-- but "what will its Integrity be in the tick my shot arrives, after everything else that is on its way".
--
-- The forecast adds up, for one unit:
--   * shots already in flight toward it (entities of kind "projectile" with a targetId), and
--   * the next attacks of everything that has it as its target and stands in range, on each attacker's rhythm.
-- Damage, attack rate and projectile speed of Drones, towers and camps are published numbers
-- (cyberlane.init.balance); for Operatives they follow from the public build. The rhythm of an attacker is
-- learned from the `attack` events of the windows before.
--
-- Time is counted in steps from the view: step 0 is the next tick the simulation runs. Your own attack, ordered
-- now, is applied one command window later, fires when it is ready and in range, and flies.
--
-- local lasthit = require("cyberlane.lasthit")
-- local forecast = lasthit.new(init)          -- once
-- forecast:update(view)                       -- every window
local programs = require("cyberlane.programs")

local sqrt, max, min, ceil, floor = math.sqrt, math.max, math.min, math.ceil, math.floor

local L = {}
local Forecast = {}
Forecast.__index = Forecast

--- lasthit.new(init) -> forecast
--- A forecast for one match. `init` is the table `on_start` receives.
function L.new(init)
  return setmetatable({ init = init, last_attack = {}, tick = 0, cache_tick = -1, cache = {} }, Forecast)
end

--- forecast:update(view)
--- Reads the `attack` events of the window: when each attacker last fired. Call once per window.
function Forecast:update(view)
  local last = self.last_attack
  local events = view.events
  for i = 1, #events do
    local ev = events[i]
    if ev.type == "attack" then last[ev.attacker] = ev.tick end
  end
  self.tick = view.tick
  -- Forget attackers that have been silent for five seconds; handles are not reused.
  if view.tick % 150 < self.init.windowTicks then
    for id, tick in pairs(last) do
      if view.tick - tick > 150 then last[id] = nil end
    end
  end
end

local function cooldown_ticks(rate, per_second)
  return max(1, floor(rate / per_second + 0.5))
end

-- The published numbers of the Wrecker: the neutral machine in its pit, and its mech on a lane (a Drone of
-- subtype "wrecker"). nil for every other unit and on a balance without objectives.
local function wrecker_numbers(balance, unit)
  if unit.subtype ~= "wrecker" then return nil end
  local w = balance.objectives and balance.objectives.wrecker
  if not w then return nil end
  if unit.kind == "drone" then return w.mech end
  return w.neutral
end

-- Published attack numbers of a unit, and its damage. Operatives: from the public build.
local function attack_of(self, view, unit)
  local balance = self.init.balance
  local kind = unit.kind
  if kind == "drone" then
    local t = balance.drones.types[unit.subtype] or wrecker_numbers(balance, unit)
    return t and t.attack
  elseif kind == "neutral" then
    local t = balance.camps.types[unit.subtype] or wrecker_numbers(balance, unit)
    return t and t.attack
  elseif kind == "operative" then
    local player = view.players[unit.seat + 1]
    if not player then return nil end
    local stats = programs.stats(player, balance)
    local base = balance.operative.attack
    return { damage = stats.weaponPower, type = base.type, range = base.range, attacksPerSecond = stats.attacksPerSecond, projectileSpeed = base.projectileSpeed }
  elseif balance.structures[kind] then
    return balance.structures[kind].attack
  end
  return nil
end

--- lasthit.defence(init, view, unit, damage_type) -> number
--- Plating (against "kinetic") or Firewall (against "tech") of a unit as published: Drones and camps from the
--- balance numbers, Operatives from their public build. "override" damage meets no defence.
function L.defence(init, view, unit, damage_type)
  if damage_type == "override" then return 0 end
  local balance = init.balance
  local key = damage_type == "tech" and "firewall" or "plating"
  if unit.kind == "drone" then
    local t = balance.drones.types[unit.subtype] or wrecker_numbers(balance, unit)
    return t and t[key] or 0
  elseif unit.kind == "neutral" then
    local t = balance.camps.types[unit.subtype] or wrecker_numbers(balance, unit)
    return t and t[key] or 0
  elseif unit.kind == "operative" then
    local player = view.players[unit.seat + 1]
    return player and programs.stats(player, balance)[key] or balance.operative[key]
  elseif balance.structures[unit.kind] then
    return balance.structures[unit.kind][key] or 0
  end
  return 0
end

--- lasthit.mitigate(amount, defence, base) -> number
--- Damage after a defence: amount * base / (base + defence), with `base` from balance.mitigation.base.
function L.mitigate(amount, defence, base)
  return amount * base / (base + max(0, defence))
end

--- lasthit.flight_steps(distance, target_radius, speed_per_tick) -> steps
--- Steps a homing shot fired now needs to reach a target: it hits in the step in which the rest of the way to
--- the target's edge is within one step of flight. A speed of 0 means the hit lands at once (melee).
function L.flight_steps(distance, target_radius, speed_per_tick)
  if speed_per_tick <= 0 then return 0 end
  return max(1, ceil((distance - target_radius) / speed_per_tick))
end

--- forecast:my_damage(view, target) -> number
--- What one basic attack of yours takes from a target: your attack damage against its published Plating.
function Forecast:my_damage(view, target)
  local init = self.init
  local attack = init.balance.operative.attack
  return L.mitigate(view.self.attackDamage, L.defence(init, view, target, attack.type), init.balance.mitigation.base)
end

--- forecast:my_landing(view, target) -> step, fire_step
--- The step in which your basic attack lands if you order it now, and the step in which it is fired: after the
--- command window, when the attack is ready, after walking into range if you are not in it, plus the flight.
function Forecast:my_landing(view, target)
  local init = self.init
  local me = view.self
  local rate = init.tickRate
  local dx, dy = target.x - me.x, target.y - me.y
  local d = sqrt(dx * dx + dy * dy)
  local fire = max(init.windowTicks, me.attackReadyIn)
  local gap = d - target.radius - me.attackRange
  if gap > 0 then
    -- Walking starts when the command is applied.
    local walk = init.windowTicks + ceil(gap / max(0.01, me.moveSpeed / rate))
    fire = max(fire, walk)
    d = me.attackRange + target.radius
  end
  local speed = init.balance.operative.attack.projectileSpeed / rate
  return fire + L.flight_steps(d, target.radius, speed), fire
end

-- Everything that will land on `unit`, as a list of { step, amount }, sorted by step.
local function incoming(self, view, unit)
  if self.cache_tick ~= view.tick then
    self.cache_tick = view.tick
    self.cache = {}
  end
  local cached = self.cache[unit.id]
  if cached then return cached end
  local init = self.init
  local rate = init.tickRate
  local base = init.balance.mitigation.base
  local hits = {}
  local id = unit.id
  local horizon = 3 * rate
  local by_id
  local entities = view.entities
  for i = 1, #entities do
    local e = entities[i]
    if e.targetId == id and e.id ~= view.self.id then
      if e.kind == "projectile" then
        -- A shot in flight: who fired it tells how hard it hits and how fast it flies.
        local attack
        if e.sourceId then
          if not by_id then
            by_id = {}
            for k = 1, #entities do by_id[entities[k].id] = entities[k] end
            for k = 1, #view.structures do by_id[view.structures[k].id] = view.structures[k] end
          end
          local source = by_id[e.sourceId]
          if source then attack = attack_of(self, view, source) end
        end
        -- A shot whose owner is out of sight: counted as a ranged Drone's.
        attack = attack or init.balance.drones.types.ranged.attack
        local dx, dy = unit.x - e.x, unit.y - e.y
        local d = sqrt(dx * dx + dy * dy)
        local speed = attack.projectileSpeed / rate
        local step = speed > 0 and max(0, ceil((d - unit.radius) / speed) - 1) or 0
        hits[#hits + 1] = { step = step, amount = L.mitigate(attack.damage, L.defence(init, view, unit, attack.type), base) }
      else
        local attack = attack_of(self, view, e)
        if attack and attack.damage > 0 then
          local dx, dy = unit.x - e.x, unit.y - e.y
          local d = sqrt(dx * dx + dy * dy)
          if d - unit.radius <= attack.range + 0.05 then
            local cooldown = cooldown_ticks(rate, attack.attacksPerSecond)
            local last = self.last_attack[e.id]
            local fire = last and max(0, last + cooldown - view.tick) or 0
            local flight = L.flight_steps(d, unit.radius, attack.projectileSpeed / rate)
            local amount = L.mitigate(attack.damage, L.defence(init, view, unit, attack.type), base)
            while fire <= horizon do
              hits[#hits + 1] = { step = fire + flight, amount = amount }
              fire = fire + cooldown
            end
          end
        end
      end
    end
  end
  local structures = view.structures
  for i = 1, #structures do
    local s = structures[i]
    if s.targetId == id and s.status == "up" then
      local attack = attack_of(self, view, s)
      if attack then
        local dx, dy = unit.x - s.x, unit.y - s.y
        local d = sqrt(dx * dx + dy * dy)
        local cooldown = cooldown_ticks(rate, attack.attacksPerSecond)
        local last = self.last_attack[s.id]
        local fire = last and max(0, last + cooldown - view.tick) or 0
        local flight = L.flight_steps(d, unit.radius, attack.projectileSpeed / rate)
        local amount = L.mitigate(attack.damage, L.defence(init, view, unit, attack.type), base)
        while fire <= horizon do
          hits[#hits + 1] = { step = fire + flight, amount = amount }
          fire = fire + cooldown
        end
      end
    end
  end
  table.sort(hits, function(a, b) return a.step < b.step end)
  self.cache[unit.id] = hits
  return hits
end

--- forecast:incoming(view, unit) -> list
--- Everything the view shows on its way to a unit within the next three seconds, as { step, amount } in
--- order: shots in flight and the coming attacks of whatever has it as its target. Your own attacks are not in it.
function Forecast:incoming(view, unit)
  return incoming(self, view, unit)
end

--- forecast:health_before(view, unit, step) -> integrity, same_step
--- The Integrity a unit will have when `step` begins, after everything that lands earlier, and the damage of
--- others that lands in that same step. Shields count as Integrity.
function Forecast:health_before(view, unit, step)
  local hits = incoming(self, view, unit)
  local h = unit.integrity + (unit.shield or 0)
  local same = 0
  for i = 1, #hits do
    local hit = hits[i]
    if hit.step < step then
      h = h - hit.amount
    elseif hit.step == step then
      same = same + hit.amount
    else
      break
    end
  end
  return h, same
end

--- forecast:can_last_hit(view, target) -> boolean, margin
--- True if a basic attack ordered now is the killing blow: the target still lives when your shot arrives, your
--- damage is enough for what is left, and nothing else arriving in the same step would kill it on its own.
--- `margin` is your damage minus the Integrity left at that moment (the smaller, the closer the call).
function Forecast:can_last_hit(view, target)
  local land = self:my_landing(view, target)
  local h, same = self:health_before(view, target, land)
  local damage = self:my_damage(view, target)
  if h <= 0 or same >= h then return false, damage - h end
  return damage >= h, damage - h
end

--- lasthit.reward(init, unit) -> credits
--- What the killing blow on a Drone or camp member pays, from the published numbers.
function L.reward(init, unit)
  if unit.kind == "drone" then
    local t = init.balance.drones.types[unit.subtype] or wrecker_numbers(init.balance, unit)
    return t and (t.lastHitCredits or t.killCredits) or 0
  elseif unit.kind == "neutral" then
    local t = init.balance.camps.types[unit.subtype] or wrecker_numbers(init.balance, unit)
    return t and t.credits or 0
  end
  return 0
end

--- forecast:pick(view, candidates) -> unit or nil
--- Of the candidates, the one to attack right now for a last hit: the highest reward, then the closest call.
function Forecast:pick(view, candidates)
  local best, best_reward, best_margin
  for i = 1, #candidates do
    local c = candidates[i]
    local ok, margin = self:can_last_hit(view, c)
    if ok then
      local reward = L.reward(self.init, c)
      if not best or reward > best_reward or (reward == best_reward and (margin < best_margin or (margin == best_margin and c.id < best.id))) then
        best, best_reward, best_margin = c, reward, margin
      end
    end
  end
  return best
end

--- forecast:pending(view, candidates) -> unit or nil
--- A candidate you should save your attack for: you cannot kill it with a shot ordered now, but it will be
--- dead before the shot after that could arrive. Attacking anything else now gives that last hit away.
function Forecast:pending(view, candidates)
  local init = self.init
  local me = view.self
  local best, best_step
  for i = 1, #candidates do
    local c = candidates[i]
    local land, fire = self:my_landing(view, c)
    local damage = self:my_damage(view, c)
    local h_now = self:health_before(view, c, land)
    if h_now > damage then
      -- The shot after this one: one attack cooldown later.
      local next_land = land + me.attackCooldown
      local h_next = self:health_before(view, c, next_land)
      if h_next <= 0 then
        if not best or fire < best_step then best, best_step = c, fire end
      end
    end
  end
  return best
end

--- forecast:can_spare(view, candidates) -> boolean
--- True if this attack can go elsewhere (a deny, an Operative, a tower) without risking a last hit: none of
--- the candidates will be down to what one shot of yours takes by the time your next shot could arrive. This
--- is the careful version of `pending`; forecasts are estimates, and a Drone that new attackers turn on dies
--- sooner than predicted.
function Forecast:can_spare(view, candidates)
  local me = view.self
  for i = 1, #candidates do
    local c = candidates[i]
    local land = self:my_landing(view, c)
    if self:health_before(view, c, land + me.attackCooldown) <= self:my_damage(view, c) then return false end
  end
  return true
end

--- forecast:pick_deny(view, own_drones [, options]) -> unit or nil
--- One of your own Drones to finish now so that the enemy gets only the reduced share: your shot would be the
--- killing blow, and the Drone is below options.share of its Integrity (default 0.5; the rules allow a deny at
--- any Integrity, the threshold only keeps you from shooting healthy Drones).
function Forecast:pick_deny(view, own_drones, options)
  local share = options and options.share or 0.5
  local best, best_margin
  for i = 1, #own_drones do
    local c = own_drones[i]
    if c.integrity <= c.maxIntegrity * share then
      local ok, margin = self:can_last_hit(view, c)
      if ok and (not best or margin < best_margin) then best, best_margin = c, margin end
    end
  end
  return best
end

return L
