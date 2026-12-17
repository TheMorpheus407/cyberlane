-- Choosing targets: small pure functions over lists of units from the view, and a duel estimate from what is
-- public about an enemy.
--
-- local targeting = require("cyberlane.targeting")
local programs = require("cyberlane.programs")

local sqrt, max, huge = math.sqrt, math.max, math.huge

local G = {}

--- targeting.in_reach(me, unit [, extra]) -> boolean
--- True if a unit is within your attack range plus `extra` metres, measured from your centre to its edge.
function G.in_reach(me, unit, extra)
  local dx, dy = unit.x - me.x, unit.y - me.y
  return sqrt(dx * dx + dy * dy) - unit.radius <= me.attackRange + (extra or 0)
end

--- targeting.within(list, x, y, radius) -> list
--- The units of a list whose centre lies within `radius` metres of a point.
function G.within(list, x, y, radius)
  local out = {}
  local r2 = radius * radius
  for i = 1, #list do
    local dx, dy = list[i].x - x, list[i].y - y
    if dx * dx + dy * dy <= r2 then out[#out + 1] = list[i] end
  end
  return out
end

--- targeting.count_near(list, x, y, radius) -> number
--- How many units of a list lie within `radius` metres of a point.
function G.count_near(list, x, y, radius)
  local n = 0
  local r2 = radius * radius
  for i = 1, #list do
    local dx, dy = list[i].x - x, list[i].y - y
    if dx * dx + dy * dy <= r2 then n = n + 1 end
  end
  return n
end

--- targeting.nearest(list, x, y) -> unit or nil, metres
--- The unit of a list nearest to a point (ties: the lower handle), and its distance.
function G.nearest(list, x, y)
  local best, best_d = nil, huge
  for i = 1, #list do
    local dx, dy = list[i].x - x, list[i].y - y
    local d = dx * dx + dy * dy
    if d < best_d or (d == best_d and best and list[i].id < best.id) then best, best_d = list[i], d end
  end
  if not best then return nil, huge end
  return best, sqrt(best_d)
end

--- targeting.lowest(list) -> unit or nil
--- The unit with the least Integrity (ties: the lower handle).
function G.lowest(list)
  local best
  for i = 1, #list do
    local e = list[i]
    if not best or e.integrity < best.integrity or (e.integrity == best.integrity and e.id < best.id) then best = e end
  end
  return best
end

--- targeting.best(list, score) -> unit or nil, number
--- The unit for which score(unit) is highest; units for which it returns nil are skipped (ties: the lower handle).
function G.best(list, score)
  local best, best_s
  for i = 1, #list do
    local s = score(list[i])
    if s and (not best or s > best_s or (s == best_s and list[i].id < best.id)) then best, best_s = list[i], s end
  end
  return best, best_s
end

--- targeting.time_to_kill(integrity, damage_per_second, defence, base) -> seconds
--- Seconds to bring down `integrity` with a damage rate against a defence (mitigation as in the rules:
--- damage * base / (base + defence)).
function G.time_to_kill(integrity, damage_per_second, defence, base)
  local dps = damage_per_second * base / (base + max(0, defence))
  if dps <= 0 then return huge end
  return integrity / dps
end

--- targeting.burst(view, seat, target [, tracker]) -> number
--- The damage a player's active Programs would deal to `target` if all of them that may be ready were cast now:
--- each Program's damage as its definition tells it (cyberlane.programs.damage), with the owner's standing stats
--- and the target's defences. Your own Programs count if they hold a charge; another player's count unless the
--- tracker saw them cast less than a recharge ago. Without a tracker every Program of another player counts.
function G.burst(view, seat, target, tracker)
  local init = require("cyberlane").init
  local player = view.players[seat + 1]
  if not player then return 0 end
  local stats = programs.stats(player, init.balance)
  local own = seat == view.seat
  local total = 0
  local list = player.build.programs
  for i = 1, #list do
    local def = list[i]
    if def.root.block == "act.active" then
      local ready
      if own then
        ready = false
        for k = 1, #view.self.programs do
          local state = view.self.programs[k]
          if state.id == def.id then ready = state.charges >= 1 end
        end
      else
        ready = tracker == nil or tracker:may_be_ready(seat, def)
      end
      if ready then total = total + programs.damage(def, stats, target) end
    end
  end
  return total
end

--- targeting.duel(view, enemy [, allies, enemies, tracker]) -> kill_seconds, die_seconds
--- A rough estimate of a fight from what is public: how long you (and `allies` - 1 others with you) need to
--- kill this enemy Operative, and how long it (and `enemies` - 1 others like it) needs to kill you. Basic
--- attacks on both sides, the enemy's numbers from its public build. With a tracker the Programs count too:
--- what each side could cast right now (targeting.burst) comes off the other's Integrity before the shooting
--- starts. Temporary effects, healing and shields that are not up yet are not in it.
function G.duel(view, enemy, allies, enemies, tracker)
  local init = require("cyberlane").init
  local me = view.self
  local base = init.balance.mitigation.base
  local player = view.players[enemy.seat + 1]
  local theirs = programs.stats(player, init.balance)
  local my_dps = me.attackDamage * init.tickRate / me.attackCooldown
  local their_integrity = enemy.integrity + (enemy.shield or 0)
  local my_integrity = me.integrity + me.shield
  if tracker then
    local as_target = { integrity = enemy.integrity, maxIntegrity = enemy.maxIntegrity, plating = theirs.plating, firewall = theirs.firewall }
    their_integrity = math.max(1, their_integrity - G.burst(view, view.seat, as_target, tracker))
    my_integrity = math.max(1, my_integrity - G.burst(view, enemy.seat, me, tracker) * (enemies or 1))
  end
  local kill = G.time_to_kill(their_integrity, my_dps * (allies or 1), theirs.plating, base)
  local die = G.time_to_kill(my_integrity, theirs.weaponPower * theirs.attacksPerSecond * (enemies or 1), me.plating, base)
  return kill, die
end

--- targeting.focus(view, enemies [, options]) -> unit or nil
--- Which enemy Operative to shoot: among those within your attack range plus options.extra metres (default
--- 4), the one you kill fastest; one that cannot move or act counts as a third easier. options.prefer is a
--- handle that wins if it is among them (the one who is shooting at you, say).
function G.focus(view, enemies, options)
  options = options or {}
  local me = view.self
  local extra = options.extra or 4
  local best, best_s
  for i = 1, #enemies do
    local e = enemies[i]
    if e.kind == "operative" and G.in_reach(me, e, extra) then
      if options.prefer and e.id == options.prefer then return e end
      local s = e.integrity + (e.shield or 0)
      if e.disabled or e.rooted then s = s * 0.67 end
      if not best or s < best_s or (s == best_s and e.id < best.id) then best, best_s = e, s end
    end
  end
  return best
end

return G
