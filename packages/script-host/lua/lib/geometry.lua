-- Geometry on the plane of the map: metres, x to the right, y down. Points are passed as numbers or as any table
-- with x and y (units from the view are such tables).
--
-- local geo = require("cyberlane.geometry")
local sqrt, abs, max, min = math.sqrt, math.abs, math.max, math.min

local geo = {}

--- geometry.dist(ax, ay, bx, by) -> metres
--- Distance between two points.
function geo.dist(ax, ay, bx, by)
  local dx, dy = ax - bx, ay - by
  return sqrt(dx * dx + dy * dy)
end

--- geometry.dist2(ax, ay, bx, by) -> square metres
--- Squared distance: cheaper where only a comparison is needed.
function geo.dist2(ax, ay, bx, by)
  local dx, dy = ax - bx, ay - by
  return dx * dx + dy * dy
end

--- geometry.between(a, b) -> metres
--- Distance between two things with x and y, centre to centre.
function geo.between(a, b)
  local dx, dy = a.x - b.x, a.y - b.y
  return sqrt(dx * dx + dy * dy)
end

--- geometry.gap(a, b) -> metres
--- Distance from the centre of `a` to the edge of `b`: what attack and cast ranges are measured in.
function geo.gap(a, b)
  local dx, dy = a.x - b.x, a.y - b.y
  return sqrt(dx * dx + dy * dy) - (b.radius or 0)
end

--- geometry.normalize(dx, dy) -> ux, uy, length
--- The unit vector of a direction and its length; (0, 0, 0) for no direction.
function geo.normalize(dx, dy)
  local len = sqrt(dx * dx + dy * dy)
  if len < 1e-9 then return 0, 0, 0 end
  return dx / len, dy / len, len
end

--- geometry.toward(ax, ay, bx, by, metres) -> x, y
--- The point `metres` from a in the direction of b. Negative metres lead away from b.
function geo.toward(ax, ay, bx, by, metres)
  local dx, dy = bx - ax, by - ay
  local len = sqrt(dx * dx + dy * dy)
  if len < 1e-9 then return ax, ay end
  return ax + dx / len * metres, ay + dy / len * metres
end

--- geometry.lerp(ax, ay, bx, by, t) -> x, y
--- The point a share t of the way from a to b.
function geo.lerp(ax, ay, bx, by, t)
  return ax + (bx - ax) * t, ay + (by - ay) * t
end

--- geometry.perp(ux, uy) -> px, py
--- The direction turned a quarter to the left.
function geo.perp(ux, uy)
  return -uy, ux
end

--- geometry.dot(ax, ay, bx, by) -> number
--- The scalar product of two vectors: positive if they point the same way.
function geo.dot(ax, ay, bx, by)
  return ax * bx + ay * by
end

--- geometry.cross(ax, ay, bx, by) -> number
--- z of the cross product: positive if b is to the left of a.
function geo.cross(ax, ay, bx, by)
  return ax * by - ay * bx
end

--- geometry.project(px, py, ax, ay, ux, uy) -> along, across
--- A point in the frame of a ray from a along the unit vector u: metres along it, and metres to its left
--- (negative: to its right).
function geo.project(px, py, ax, ay, ux, uy)
  local rx, ry = px - ax, py - ay
  return rx * ux + ry * uy, rx * -uy + ry * ux
end

--- geometry.closest_on_segment(px, py, ax, ay, bx, by) -> x, y, t
--- The point of the segment a-b nearest to p, and its share t of the way from a to b.
function geo.closest_on_segment(px, py, ax, ay, bx, by)
  local vx, vy = bx - ax, by - ay
  local len2 = vx * vx + vy * vy
  local t = 0
  if len2 > 0 then t = max(0, min(1, ((px - ax) * vx + (py - ay) * vy) / len2)) end
  return ax + vx * t, ay + vy * t, t
end

--- geometry.dist_to_segment(px, py, ax, ay, bx, by) -> metres
--- Distance from p to the segment a-b.
function geo.dist_to_segment(px, py, ax, ay, bx, by)
  local x, y = geo.closest_on_segment(px, py, ax, ay, bx, by)
  return geo.dist(px, py, x, y)
end

--- geometry.in_circle(px, py, cx, cy, radius) -> boolean
--- True if p lies in the circle.
function geo.in_circle(px, py, cx, cy, radius)
  local dx, dy = px - cx, py - cy
  return dx * dx + dy * dy <= radius * radius
end

--- geometry.in_strip(px, py, ax, ay, ux, uy, length, half_width) -> boolean
--- True if p lies in the rectangle that starts at a, runs `length` along the unit vector u and reaches
--- `half_width` to each side: the path of a line shot, or a line area.
function geo.in_strip(px, py, ax, ay, ux, uy, length, half_width)
  local along, across = geo.project(px, py, ax, ay, ux, uy)
  return along >= 0 and along <= length and abs(across) <= half_width
end

--- geometry.in_cone(px, py, ax, ay, ux, uy, range, angle_degrees) -> boolean
--- True if p lies in the sector at a that opens `angle_degrees` (full angle) around the unit vector u.
function geo.in_cone(px, py, ax, ay, ux, uy, range, angle_degrees)
  local rx, ry = px - ax, py - ay
  local d = sqrt(rx * rx + ry * ry)
  if d > range then return false end
  if d < 1e-9 then return true end
  return (rx * ux + ry * uy) / d >= math.cos(math.rad(angle_degrees / 2))
end

--- geometry.intercept(sx, sy, speed, tx, ty, tvx, tvy) -> x, y, seconds or nil
--- Where to aim a shot of `speed` fired from s so that it meets a target at t that keeps its velocity: the
--- meeting point and the flight time. nil if the shot never catches the target.
function geo.intercept(sx, sy, speed, tx, ty, tvx, tvy)
  local rx, ry = tx - sx, ty - sy
  local a = tvx * tvx + tvy * tvy - speed * speed
  local b = 2 * (rx * tvx + ry * tvy)
  local c = rx * rx + ry * ry
  local t
  if abs(a) < 1e-9 then
    if abs(b) < 1e-9 then return nil end
    t = -c / b
  else
    local disc = b * b - 4 * a * c
    if disc < 0 then return nil end
    local root = sqrt(disc)
    local t1, t2 = (-b - root) / (2 * a), (-b + root) / (2 * a)
    t = min(t1, t2)
    if t < 0 then t = max(t1, t2) end
  end
  if t == nil or t < 0 then return nil end
  return tx + tvx * t, ty + tvy * t, t
end

--- geometry.walkable(map, x, y [, clearance]) -> boolean
--- True if a point lies on the map's ground with `clearance` metres to the nearest edge (default 0). Reads
--- the walkable shapes of `cyberlane.init.map`; structures standing on the ground are not considered.
function geo.walkable(map, x, y, clearance)
  clearance = clearance or 0
  local shapes = map.walkable
  for i = 1, #shapes do
    local s = shapes[i]
    local dx, dy
    if s.shape == "disc" then
      dx, dy = x - s.x, y - s.y
    else
      local cx, cy = geo.closest_on_segment(x, y, s.ax, s.ay, s.bx, s.by)
      dx, dy = x - cx, y - cy
    end
    local r = s.r - clearance
    if r > 0 and dx * dx + dy * dy <= r * r then return true end
  end
  return false
end

-- ---- lanes -------------------------------------------------------------------------------------------------------

--- geometry.lane(map, lane_id, team) -> lane
--- A lane as a line from your base to the enemy base: { id, pts = { {x, y}, ... }, cum = { arc length at each
--- point }, length }. Unknown ids give the map's first lane.
function geo.lane(map, lane_id, team)
  local lane = map.lanes[1]
  for i = 1, #map.lanes do
    if map.lanes[i].id == lane_id then lane = map.lanes[i] end
  end
  local own, enemy
  for i = 1, #map.bases do
    if map.bases[i].team == team then own = map.bases[i] else enemy = map.bases[i] end
  end
  local pts = { { x = own.x, y = own.y } }
  local n = #lane.waypoints
  for i = 1, n do
    local w = lane.waypoints[team == "A" and i or n + 1 - i]
    pts[#pts + 1] = { x = w.x, y = w.y }
  end
  pts[#pts + 1] = { x = enemy.x, y = enemy.y }
  local cum = { 0 }
  for i = 2, #pts do cum[i] = cum[i - 1] + geo.dist(pts[i - 1].x, pts[i - 1].y, pts[i].x, pts[i].y) end
  return { id = lane.id, pts = pts, cum = cum, length = cum[#cum] }
end

--- geometry.progress(lane, x, y) -> metres, distance
--- How far down the lane a point is (arc length of the nearest point of the lane's line), and how far from
--- the line it lies.
function geo.progress(lane, x, y)
  local pts, cum = lane.pts, lane.cum
  local best, best_d = 0, math.huge
  for i = 2, #pts do
    local a, b = pts[i - 1], pts[i]
    local cx, cy, t = geo.closest_on_segment(x, y, a.x, a.y, b.x, b.y)
    local d = geo.dist2(x, y, cx, cy)
    if d < best_d then
      best_d = d
      best = cum[i - 1] + t * (cum[i] - cum[i - 1])
    end
  end
  return best, sqrt(best_d)
end

--- geometry.point_at(lane, metres) -> x, y
--- The point of the lane's line at an arc length (clamped to the line).
function geo.point_at(lane, metres)
  local pts, cum = lane.pts, lane.cum
  local s = max(0, min(lane.length, metres))
  for i = 2, #pts do
    if s <= cum[i] then
      local seg = cum[i] - cum[i - 1]
      local t = seg > 0 and (s - cum[i - 1]) / seg or 0
      return pts[i - 1].x + (pts[i].x - pts[i - 1].x) * t, pts[i - 1].y + (pts[i].y - pts[i - 1].y) * t
    end
  end
  return pts[#pts].x, pts[#pts].y
end

--- geometry.lane_direction(lane, metres) -> ux, uy
--- The direction of the lane toward the enemy base at an arc length.
function geo.lane_direction(lane, metres)
  local ax, ay = geo.point_at(lane, metres - 0.5)
  local bx, by = geo.point_at(lane, metres + 0.5)
  local ux, uy = geo.normalize(bx - ax, by - ay)
  return ux, uy
end

return geo
