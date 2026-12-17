-- Assist: the combo trigger, with two keys.
--
-- Control first, then everything that hurts into the target while it cannot walk away. The script finds the
-- combo in your build by itself: the opener is your first Program that stuns, roots or knocks up; the
-- follow-ups are your other Programs that deal damage to an enemy. It fires when an enemy Operative is in the
-- opener's range and every part is ready, and it sends each follow-up as soon as it will arrive inside the
-- hold (usually one command window after the opener; see require("cyberlane.combo")).
--
-- It also follows up on a hold it did not cause: when a team mate stuns an enemy in your range, your damage
-- goes in.
--
-- Keys (the manifest declares them; the settings' key list rebinds them):
--   engage (Space)  everything at the nearest enemy Operative you see: the combo when it is ready and in range,
--                   otherwise each Program the moment the target is in its range, and your attack in between
--                   (which walks you up to it). It ends after five seconds, when the target is out of sight, or
--                   when you press the key again.
--   push (V)        walks your lane to the next enemy structure and fights what comes into range on the way (an
--                   attack-move). It ends when you press the key again or walk by hand.
--
-- It draws for you alone: your attack range as a cyan ring, and while a key's work runs ENGAGE under your
-- Operative with the target bracketed in red, or PUSH with the way ahead in yellow.
--
-- Parameters (all optional):
--   opener   id of the Program to open with (default: found in your build)
--   follow   list of ids to follow up with, in order (default: found in your build)
--   below    only open on an enemy whose Integrity share is at or below this (default 1: always)
--
-- Level "full": the engage closes in and the push walks. A command of your hand still takes its control for a
-- second: a cast you make by hand gives your hand that Program, a walk your hand orders holds the script's
-- walking (and ends the push).
local cl = require("cyberlane")
local combo = require("cyberlane.combo")
local geo = require("cyberlane.geometry")
local programs = require("cyberlane.programs")
local resources = require("cyberlane.resources")
local targeting = require("cyberlane.targeting")
local track = require("cyberlane.track")

local ENGAGE_SECONDS = 5
-- Drawings are made again every window; this long they outlast a late window and no longer.
local SHOW = 0.4

local tracker
local sequence -- the combo, rebuilt when the build changes
local steps = {}
local revision = -1
local params
local engage -- { target = handle, until_tick = tick } while an engage runs
local pushing = false

function on_start(init)
  tracker = track.new(init)
  params = init.params
end

-- Reads the combo out of the build: one opener that holds, then the Programs that deal damage. Without an
-- opener the follow-ups are still there for a hold somebody else provides.
local first_follow = 1

local function plan(view)
  steps = {}
  local opener
  local follow = {}
  for _, def in ipairs(view.self.build.programs) do
    if programs.kind(def) == "active" then
      local holds = programs.control(def).hold > 0
      if params.opener and def.id == params.opener or (not params.opener and not opener and holds) then
        opener = def.id
      elseif not params.follow and programs.damage(def) > 0 and programs.aim(def) ~= "ally" then
        follow[#follow + 1] = def.id
      end
    end
  end
  if params.follow then follow = params.follow end
  if opener then steps[#steps + 1] = { program = opener } end
  first_follow = #steps + 1
  for _, id in ipairs(follow) do
    if id ~= opener then steps[#steps + 1] = { program = id, needs = "held" } end
  end
  sequence = combo.new(steps)
end

local function all_ready(view, from)
  for i = from, #steps do
    if not resources.ready(view, steps[i].program) then return false end
  end
  return #steps >= from
end

function on_event(event)
  if event.type ~= "key" or not event.down then return end
  local view = cl.view()
  if event.action == "engage" then
    local foe = not engage and targeting.nearest(cl.enemies("operative"), view.self.x, view.self.y)
    engage = foe and { target = foe.id, until_tick = view.tick + cl.ticks(ENGAGE_SECONDS) } or nil
  elseif event.action == "push" then
    pushing = not pushing
  end
end

-- One window of the engage: false once it is over.
local function engage_step(view)
  local foe = cl.unit(engage.target)
  if not foe or view.tick > engage.until_tick then
    engage = nil
    return false
  end
  local me = view.self
  if sequence:active() then
    sequence:step(view, tracker)
    return true
  end
  if first_follow == 2 and all_ready(view, 1) and geo.gap(me, foe) <= programs.cast_range(cl.program(steps[1].program)) - 0.2 then
    sequence:start(foe)
    sequence:step(view, tracker)
    return true
  end
  for _, s in ipairs(steps) do
    local def = cl.program(s.program)
    if def and resources.ready(view, s.program) and geo.gap(me, foe) <= programs.cast_range(def) then
      combo.cast_at(view, def, foe, tracker)
      return true
    end
  end
  if me.order ~= "attack" or me.targetId ~= foe.id then cl.attack(foe) end
  return true
end

-- Where the push walks: just inside attack range of the next standing enemy structure of the nearest lane, on
-- this side of it; the Core once the lane is open.
local function push_point(view)
  local me = view.self
  local lane, off
  for _, l in ipairs(cl.init.map.lanes) do
    local line = geo.lane(cl.init.map, l.id, cl.init.team)
    local _, d = geo.progress(line, me.x, me.y)
    if not off or d < off then lane, off = line, d end
  end
  local goal, at
  for _, s in ipairs(cl.structures("enemy")) do
    if s.status == "up" and (s.lane == lane.id or s.kind == "core") then
      local p = geo.progress(lane, s.x, s.y)
      if not at or p < at then goal, at = s, p end
    end
  end
  if not goal then return nil end
  return geo.toward(goal.x, goal.y, me.x, me.y, goal.radius + me.attackRange - 0.5)
end

local function push_step(view)
  local me = view.self
  if cl.control().hand.movement > view.tick then
    pushing = false
    return
  end
  if me.order == "attack" then return end
  local x, y = push_point(view)
  if not x then
    pushing = false
    return
  end
  cl.draw_line(me, { x = x, y = y }, { key = "push", color = "yellow", seconds = SHOW })
  local am = me.attackMove
  if am and geo.dist(am.x, am.y, x, y) < 1 then return end
  cl.attack_move(x, y)
end

function on_window(view)
  tracker:update(view)
  local me = view.self
  if me.revision ~= revision then
    revision = me.revision
    plan(view)
  end
  if not me.alive then
    engage, pushing = nil, false
    return
  end
  -- What it shows you alone: your attack range always, and what a key set going while it runs.
  cl.draw_ring(me, me.attackRange, { key = "range", color = "cyan", seconds = SHOW })
  if engage and engage_step(view) then
    cl.draw_marker(engage.target, { key = "target", color = "red", seconds = SHOW })
    cl.draw_text("ENGAGE", me, { key = "mode", color = "red", seconds = SHOW })
    return
  end
  if pushing then push_step(view) end
  if pushing then cl.draw_text("PUSH", me, { key = "mode", color = "yellow", seconds = SHOW }) end
  if #steps == 0 then return end
  if sequence:active() then
    sequence:step(view, tracker)
    return
  end
  local below = params.below or 1
  for _, foe in ipairs(cl.enemies("operative")) do
    local held = combo.hold_ticks(foe) > 0
    if held and all_ready(view, first_follow) then
      -- Somebody holds it already: go straight to the follow-ups.
      local def = cl.program(steps[first_follow].program)
      if geo.gap(me, foe) <= programs.cast_range(def) then
        sequence:start(foe, first_follow)
        sequence:step(view, tracker)
        return
      end
    elseif not held and first_follow == 2 and all_ready(view, 1) and foe.integrity <= below * foe.maxIntegrity then
      local def = cl.program(steps[1].program)
      if geo.gap(me, foe) <= programs.cast_range(def) - 0.2 then
        sequence:start(foe)
        sequence:step(view, tracker)
        return
      end
    end
  end
end
