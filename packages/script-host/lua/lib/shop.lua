-- Shopping with price quotes.
--
-- There is no price list. A build has one price, P(E), over everything in it; a purchase replaces the whole
-- build and costs max(0, P(new) - P(old)). What one more Augment or another Program costs therefore depends on
-- what you already own, and the only way to know is to ask: cyberlane.price(build) answers at once from the
-- public price function, cyberlane.quote(build) asks the rules core (which also knows reservations).
--
-- This module turns "ask, compare, buy" into a few functions: editing builds, comparing variants by price, and
-- a planner that works through a build order.
--
-- local shop = require("cyberlane.shop")
local cl = require("cyberlane")

local max, floor, huge = math.max, math.floor, math.huge

local S = {}

-- ---- editing builds ----------------------------------------------------------------------------------------------

--- shop.with_augment(build, id [, levels]) -> build
--- A copy of a build with `levels` added to an Augment (default 1; negative numbers step it down, floored at 0).
function S.with_augment(build, id, levels)
  local out = cl.copy(build)
  out.augments[id] = max(0, (out.augments[id] or 0) + (levels or 1))
  return out
end

--- shop.with_program(build, definition) -> build
--- A copy of a build with a Program added; a Program with the same id is replaced.
function S.with_program(build, definition)
  local out = cl.copy(build)
  local list = out.programs
  for i = 1, #list do
    if list[i].id == definition.id then
      list[i] = cl.copy(definition)
      return out
    end
  end
  list[#list + 1] = cl.copy(definition)
  return out
end

--- shop.without_program(build, id) -> build
--- A copy of a build without the Program of that id.
function S.without_program(build, id)
  local out = cl.copy(build)
  local kept = {}
  for i = 1, #out.programs do
    if out.programs[i].id ~= id then kept[#kept + 1] = out.programs[i] end
  end
  out.programs = kept
  return out
end

--- shop.has_program(build, id) -> boolean
--- True if a build contains a Program of that id.
function S.has_program(build, id)
  for i = 1, #build.programs do
    if build.programs[i].id == id then return true end
  end
  return false
end

-- The first block of an id, searching lists in their order and named slots in the order of their names.
-- (`pairs` promises no order, and "the first" must be the same block every time.)
local function find_block(node, block, depth)
  if type(node) ~= "table" or depth > 40 then return nil end
  if node.block == block then return node end
  for i = 1, #node do
    local found = find_block(node[i], block, depth + 1)
    if found then return found end
  end
  local names = {}
  for k, v in pairs(node) do
    if type(k) == "string" and type(v) == "table" then names[#names + 1] = k end
  end
  table.sort(names)
  for i = 1, #names do
    local found = find_block(node[names[i]], block, depth + 1)
    if found then return found end
  end
  return nil
end

--- shop.tune(definition, block, key, value) -> definition
--- A copy of a Program definition with one parameter changed on its first block of that id, for example
--- shop.tune(def, "del.line", "range", 10). The block may be anywhere in the tree.
function S.tune(definition, block, key, value)
  local out = cl.copy(definition)
  local node = find_block(out.root, block, 0)
  if not node then error("shop.tune: the Program has no block " .. tostring(block), 2) end
  node[key] = value
  return out
end

-- ---- prices ------------------------------------------------------------------------------------------------------

--- shop.cost(view, build) -> credits or nil, reason, errors
--- What buying a build would cost you now: max(0, P(build) - P(your build)), from the price preview. An
--- illegal build gives nil and the reason.
function S.cost(view, build)
  local price, reason, errors = cl.price(build)
  if not price then return nil, reason, errors end
  return max(0, price - view.self.buildPrice)
end

--- shop.refund(view, build) -> credits or nil, reason, errors
--- What selling down to `build` would pay back now: floor(sellRefund * max(0, P(your build) - P(build))).
--- An illegal build gives nil and the reason.
function S.refund(view, build)
  local price, reason, errors = cl.price(build)
  if not price then return nil, reason, errors end
  local rate = cl.init.balance.credits.sellRefund or 0
  if price >= view.self.buildPrice then return 0 end
  return floor(rate * (view.self.buildPrice - price))
end

--- shop.catalogue([build]) -> table
--- The core shop catalogue for `build` (your own build without an argument): all 15 stats, all equipped
--- Program steps, and all addable starters and attack passives.
function S.catalogue(build)
  return cl.catalogue(build or cl.build())
end

--- shop.apply_step(build, step_id) -> build or nil, step
--- Applies one core catalogue step (such as "stat:attackRange:up", "add:splitfire" or "remove:needle") to
--- `build`, returning the validated resulting build and its step metadata (with cost and refund), or nil.
function S.apply_step(build, step_id)
  local s = cl.step(build, step_id)
  if not s then return nil end
  return s.build, s
end

--- shop.cheapest(view, builds) -> build or nil, credits, index
--- Of several candidate builds, the one that costs you least, with its cost and its place in the list.
--- Illegal candidates are skipped.
function S.cheapest(view, builds)
  local best, best_cost, best_i
  for i = 1, #builds do
    local cost = S.cost(view, builds[i])
    if cost and (not best or cost < best_cost) then best, best_cost, best_i = builds[i], cost, i end
  end
  return best, best_cost, best_i
end

--- shop.prefer(view, base, better, max_extra) -> build, credits, chosen
--- "Buy the better variant if it costs less than max_extra more": returns `better` if it is legal, its cost is
--- within your Credits and at most `max_extra` above the cost of `base`; otherwise `base`. `chosen` is "better"
--- or "base".
function S.prefer(view, base, better, max_extra)
  local base_cost = S.cost(view, base)
  local better_cost = S.cost(view, better)
  if better_cost and base_cost and better_cost - base_cost <= max_extra and better_cost <= view.self.credits then
    return better, better_cost, "better"
  end
  return base, base_cost, "base"
end

--- shop.fit(view, make, values [, credits]) -> build or nil, value, cost
--- "Shrink the range until piercing is affordable": calls make(value) for each value in order (make returns a
--- build) and returns the first build you can pay with `credits` (default: your Credits), with the value that
--- made it fit and its cost. nil if none fits.
function S.fit(view, make, values, credits)
  credits = credits or view.self.credits
  for i = 1, #values do
    local build = make(values[i])
    local cost = build and S.cost(view, build)
    if cost and cost <= credits then return build, values[i], cost end
  end
  return nil
end

-- ---- a planner ---------------------------------------------------------------------------------------------------

local Planner = {}
Planner.__index = Planner

--- shop.new(plan) -> planner
--- A planner for a build order. plan.opening is a list of steps bought in order; plan.cycle is a list of
--- Augment ids bought round and round after the opening (up to each Augment's maximum level). A step is one of
--- { augment = id }, { step = step_id [, done = fn] } (any step from the core shop catalogue, up or down),
--- { program = definition }, { replace = id, program = definition } (swap one Program for another) or
--- { remove = id }. Any step may carry when = function(view, build) -> boolean: while that is false the step
--- is passed over, which is how "rebuild once the Credits allow" is written. A step may also be decided at the
--- counter: { provides = id, choose = function(view, build) -> step or nil } is done once the build has a
--- Program of that id, and until then asks `choose` which concrete step to take. While `choose` returns nil
--- the plan waits at this step (it saves up), unlike a step whose `when` is false, which is skipped. A Program
--- that a `replace` step has swapped out is not bought back by the step that first bought it.
function S.new(plan)
  return setmetatable({
    opening = plan.opening or {},
    cycle = plan.cycle or {},
    revision = -1,
    next = huge,
    unbound = false,
    sent_window = -10,
  }, Planner)
end

local function catalogue_step_done(build, step, need, retired)
  if step.done then return step.done(build) end
  local id = step.step
  local add_id = string.match(id, "^add:(.+)$")
  if add_id then return S.has_program(build, add_id) or retired[add_id] == true end
  local rem_id = string.match(id, "^remove:(.+)$")
  if rem_id then return not S.has_program(build, rem_id) end
  local stat_up = string.match(id, "^stat:([^:]+):up$")
  if stat_up then
    need[stat_up] = (need[stat_up] or 0) + 1
    return (build.augments[stat_up] or 0) >= need[stat_up]
  end
  local stat_down = string.match(id, "^stat:([^:]+):down$")
  if stat_down then return (build.augments[stat_down] or 0) <= 0 end
  return cl.step(build, id) == nil
end

local function step_done(build, step, need, retired)
  if step.choose then
    return S.has_program(build, step.provides) or retired[step.provides] == true
  elseif step.step then
    return catalogue_step_done(build, step, need, retired)
  elseif step.augment then
    need[step.augment] = (need[step.augment] or 0) + 1
    return (build.augments[step.augment] or 0) >= need[step.augment]
  elseif step.replace then
    return not S.has_program(build, step.replace) and S.has_program(build, step.program.id)
  elseif step.program then
    return S.has_program(build, step.program.id) or retired[step.program.id] == true
  elseif step.remove then
    return not S.has_program(build, step.remove)
  end
  return true
end

-- The next step for a build: the first step of the opening that is not done and whose condition holds, then the
-- cycle.
local function next_step(self, view, build)
  local need = {}
  -- A Program that a later step has replaced or removed is not bought back by the step that first bought it.
  local retired = {}
  for i = 1, #self.opening do
    local step = self.opening[i]
    if step.replace and not S.has_program(build, step.replace) and S.has_program(build, step.program.id) then retired[step.replace] = true end
  end
  -- A Program used in the last 45 seconds cannot be sold: a step that would sell it waits, and the plan goes on
  -- behind it.
  local locked = {}
  for _, state in ipairs(view.self.programs or {}) do
    if (state.sellLockedUntil or 0) > view.tick then locked[state.id] = true end
  end
  for i = 1, #self.opening do
    local step = self.opening[i]
    local waits = (step.replace and locked[step.replace]) or (step.remove and locked[step.remove])
    if not waits and not step_done(build, step, need, retired) and (not step.when or step.when(view, build)) then
      if not step.choose then return step end
      -- A step that is decided at the counter and cannot be decided yet: the plan waits here.
      return step.choose(view, build)
    end
  end
  local cycle = self.cycle
  if #cycle == 0 then return nil end
  local total = 0
  for _, level in pairs(build.augments) do total = total + level end
  local augments = cl.init.balance.augments
  for k = 0, #cycle - 1 do
    local id = cycle[(total + k) % #cycle + 1]
    local data = augments[id]
    -- Levels have no cap: a stat drops out of the cycle only when the shop offers no further level of it.
    if data and cl.step(build, "stat:" .. id .. ":up") then return { augment = id } end
  end
  return nil
end

-- Applies a step and returns (new_build, total_price) or (nil, nil) if invalid.
local function apply_and_price(build, step)
  if step.step then
    local s = cl.step(build, step.step)
    if not s then return nil, nil end
    return s.build, s.price
  elseif step.augment then
    local s = cl.step(build, "stat:" .. step.augment .. ":up")
    if s then return s.build, s.price end
    return nil, nil
  end
  local next_build = cl.copy(build)
  if step.replace then
    next_build = S.with_program(S.without_program(next_build, step.replace), step.program)
  elseif step.program then
    next_build = S.with_program(next_build, step.program)
  elseif step.remove then
    next_build = S.without_program(next_build, step.remove)
  end
  local price = cl.price(next_build)
  if not price then return nil, nil end
  return next_build, price
end

local function keeps_locked_programs(view, build)
  for _, state in ipairs(view.self.programs) do
    if (state.sellLockedUntil or 0) > view.tick and not S.has_program(build, state.id) then return false end
  end
  return true
end

--- planner:next_cost(view) -> credits
--- Cost of the next step of the plan; math.huge when nothing is left to buy or nothing can be bought right
--- now. Asked from the price preview once per build revision and at most once a second (steps with `when` or
--- `choose` can change their mind as your Credits grow).
function Planner:next_cost(view)
  local me = view.self
  if self.revision == me.revision and view.tick < (self.fresh_until or 0) then return self.next end
  self.fresh_until = view.tick + cl.init.tickRate
  local build = cl.build()
  local step = next_step(self, view, build)
  local cost = huge
  if step then
    local candidate, price = apply_and_price(build, step)
    if price and keeps_locked_programs(view, candidate) then cost = max(0, price - me.buildPrice) end
  end
  self.revision, self.next = me.revision, cost
  return cost
end

--- planner:wants_trip(view, threshold [, factor]) -> boolean
--- True if a trip to the base pays: your Credits are at least `threshold` and at least `factor` times the next
--- step's cost (default 2.5).
function Planner:wants_trip(view, threshold, factor)
  local cost = self:next_cost(view)
  return cost < huge and view.self.credits >= max(threshold, cost * (factor or 2.5))
end

--- planner:buy(view) -> boolean
--- Call it wherever a purchase is possible (view.self.canShop). Sends one transaction for as many steps of the
--- plan as your Credits cover, bound to your build revision and the previewed cost/refund; if the rules core
--- answers that the price has changed (a reservation, say), the next attempt goes out unbound. True if a
--- commit went out.
function Planner:buy(view)
  local me = view.self
  if not me.canShop then return false end
  local events = view.events
  for i = 1, #events do
    local ev = events[i]
    if ev.type == "rejected" and ev.command == "commit" and (ev.reason == "priceChanged" or ev.reason == "staleQuote") then self.unbound = true end
    if ev.type == "purchase" then self.unbound = false end
  end
  -- A commit sent in the last window has not been applied yet.
  if view.window - self.sent_window < 2 then return false end
  if self:next_cost(view) > me.credits then return false end
  local build = cl.build()
  local final_price = me.buildPrice
  local bought = 0
  for _ = 1, 12 do
    local step = next_step(self, view, build)
    if not step then break end
    local candidate, price = apply_and_price(build, step)
    if not candidate or max(0, price - me.buildPrice) > me.credits then break end
    if not keeps_locked_programs(view, candidate) then break end
    build = candidate
    final_price = price
    bought = bought + 1
  end
  if bought == 0 then return false end
  self.sent_window = view.window
  if self.unbound then return cl.commit(build) end
  local cost = max(0, final_price - me.buildPrice)
  local rate = cl.init.balance.credits.sellRefund or 0
  local refund = final_price < me.buildPrice and floor(rate * (me.buildPrice - final_price)) or 0
  local q = { revision = me.revision, cost = cost, refund = refund }
  return cl.commit(build, q)
end

return S
