-- Retreat and recall: when to leave, how to get home, and what a tower's range means for you.
--
-- Going home is walking, or an Uplink: a Program whose channel ends in a teleport to the base. A channel is
-- ended by any order to the feet, by a stun, and (if the Program says so) by any damage, so it is started only
-- where nothing will touch you for its length.
--
-- local retreat = require("cyberlane.retreat")
local cl = require("cyberlane")
local geo = require("cyberlane.geometry")
local programs = require("cyberlane.programs")
local resources = require("cyberlane.resources")

local X = {}

-- Tick at which go_home last sent the Uplink's cast.
local uplink_sent = -100000

--- retreat.spawn(init) -> x, y
--- Your spawn point: where you appear after a respawn and where an Uplink takes you.
function X.spawn(init)
  for i = 1, #init.map.bases do
    local base = init.map.bases[i]
    if base.team == init.team then
      local p = base.spawns[init.slot + 1] or base.spawns[1]
      return p.x, p.y
    end
  end
  return 0, 0
end

--- retreat.tower_at(view, x, y [, margin]) -> structure or nil
--- The standing enemy structure whose attack range covers a point (a body of your radius standing there), with
--- `margin` metres added to the range (default 0.5).
function X.tower_at(view, x, y, margin)
  local reach = view.self.radius + (margin or 0.5)
  local list = view.structures
  for i = 1, #list do
    local s = list[i]
    if s.team ~= view.team and s.status == "up" then
      local dx, dy = x - s.x, y - s.y
      local r = s.attackRange + reach
      if dx * dx + dy * dy <= r * r then return s end
    end
  end
  return nil
end

--- retreat.tower_seconds(view, structure [, floor_share]) -> seconds
--- How long you can stand in a structure's fire before your Integrity falls to `floor_share` of its maximum
--- (default 0): its published damage and attack rate against your Plating.
function X.tower_seconds(view, structure, floor_share)
  local init = cl.init
  local me = view.self
  local data = init.balance.structures[structure.kind]
  local base = init.balance.mitigation.base
  local dps = data.attack.damage * data.attack.attacksPerSecond * base / (base + me.plating)
  return (me.integrity + me.shield - me.maxIntegrity * (floor_share or 0)) / dps
end

--- retreat.tower_cover(view, structure) -> number
--- How many Drones of your team stand in the structure's range. A tower shoots Drones before Operatives, unless
--- an Operative in its range damages one of its team's Operatives.
function X.tower_cover(view, structure)
  local n = 0
  local list = view.entities
  for i = 1, #list do
    local e = list[i]
    if e.kind == "drone" and e.team == view.team then
      local dx, dy = e.x - structure.x, e.y - structure.y
      local r = structure.attackRange + e.radius
      if dx * dx + dy * dy <= r * r then n = n + 1 end
    end
  end
  return n
end

--- retreat.should(view, options) -> boolean, reason
--- The default answer to "leave now?": true with "reserve" if your Integrity is below options.reserve (default
--- 0.15 of the maximum) whatever else is true, and with "low" if it is below options.below (default 0.3) and an
--- enemy Operative is within options.near metres (default 16). With nobody around to finish you off, low
--- Integrity alone is no reason to stop pushing.
function X.should(view, options)
  options = options or {}
  local me = view.self
  local share = me.maxIntegrity > 0 and me.integrity / me.maxIntegrity or 0
  if share < (options.reserve or 0.15) then return true, "reserve" end
  if share < (options.below or 0.3) then
    local near = options.near or 16
    local list = view.entities
    for i = 1, #list do
      local e = list[i]
      if e.kind == "operative" and e.team ~= view.team then
        local dx, dy = e.x - me.x, e.y - me.y
        if dx * dx + dy * dy <= near * near then return true, "low" end
      end
    end
  end
  return false
end

--- retreat.innate_uplink() -> id or nil
--- The id of the Uplink every Operative holds without buying it, where the match has one
--- (init.balance.innateUplink): it is not in anybody's build, it costs nothing, and its charge is in
--- view.self.programs like that of a Program you bought. nil where an Uplink has to be bought.
function X.innate_uplink()
  local data = cl.init.balance.innateUplink
  if type(data) ~= "table" or not data.enabled or type(data.definition) ~= "table" then return nil end
  return data.definition.id
end

--- retreat.uplink(view) -> id or nil
--- The id of a Program that takes you home: one in your build (a channel that ends in a teleport to the base),
--- else the Uplink every Operative holds (retreat.innate_uplink).
function X.uplink(view)
  local list = view.self.build.programs
  for i = 1, #list do
    local def = list[i]
    if programs.find(def, "mob.teleport") then return def.id end
  end
  local innate = X.innate_uplink()
  if innate then
    local states = view.self.programs
    for i = 1, #states do
      if states[i].id == innate then return innate end
    end
  end
  return nil
end

--- retreat.can_uplink(view, tracker [, options]) -> boolean, reason
--- True if channelling the Uplink now is sensible: you have it and a charge, the way home is longer than
--- options.min_distance metres (default 30), you were not hit within two seconds, no enemy Operative is within
--- options.clear metres (default 14), no enemy Drone within 9 m, and no enemy tower has you in range.
function X.can_uplink(view, tracker, options)
  options = options or {}
  local id = X.uplink(view)
  if not id then return false, "no uplink" end
  if not resources.ready(view, id) then return false, "not ready" end
  local me = view.self
  local sx, sy = X.spawn(cl.init)
  if geo.dist(me.x, me.y, sx, sy) < (options.min_distance or 30) then return false, "near" end
  if tracker and tracker:hurt_within(2) then return false, "under fire" end
  local clear = options.clear or 14
  local list = view.entities
  for i = 1, #list do
    local e = list[i]
    if e.team ~= view.team and e.team ~= "N" then
      local dx, dy = e.x - me.x, e.y - me.y
      local d2 = dx * dx + dy * dy
      if e.kind == "operative" and d2 <= clear * clear then return false, "enemy near" end
      if e.kind == "drone" and d2 <= 81 then return false, "drones near" end
    end
  end
  if X.tower_at(view, me.x, me.y, 2) then return false, "tower" end
  return true
end

--- retreat.go_home(view, tracker [, options]) -> "channel", "cast", "walk" or "home"
--- One window of going home: keeps still while the Uplink channels, casts it when that is sensible
--- (retreat.can_uplink), otherwise walks to the spawn point. "home" means you stand in your base.
function X.go_home(view, tracker, options)
  local me = view.self
  if me.casting and me.casting.kind == "channel" then return "channel" end
  -- A cast sent in the last two windows is not in the view yet; walking now would end the channel it starts.
  if view.tick - uplink_sent <= 2 * cl.init.windowTicks then return "channel" end
  local sx, sy = X.spawn(cl.init)
  if me.inBase and geo.dist(me.x, me.y, sx, sy) <= 6 then return "home" end
  if X.can_uplink(view, tracker, options) then
    cl.cast(X.uplink(view))
    uplink_sent = view.tick
    return "cast"
  end
  -- Already walking there: the order stands.
  local route = me.route
  local n = #route
  if me.order == "move" and n >= 2 and geo.dist(route[n - 1], route[n], sx, sy) < 1.5 then return "walk" end
  cl.move(sx, sy)
  return "walk"
end

return X
