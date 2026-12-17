-- Charges and runtime costs: can this Program be cast now, how often, and when again.
--
-- A Program holds charges; a cast spends one and pays its cost in Bandwidth, Energy or Integrity. All of that
-- is in your view: view.self.programs has the charges, view.self the pools, the definition the cost.
--
-- local resources = require("cyberlane.resources")
local programs = require("cyberlane.programs")

local floor, huge = math.floor, math.huge

local R = {}

local function definition(view, id)
  local list = view.self.build.programs
  for i = 1, #list do
    if list[i].id == id then return list[i] end
  end
  -- The Uplink every Operative holds without buying it is in no build: its definition is in the balance data.
  local innate = require("cyberlane").init.balance.innateUplink
  if type(innate) == "table" and innate.enabled and type(innate.definition) == "table" and innate.definition.id == id then return innate.definition end
  return nil
end

--- resources.state(view, id) -> state or nil
--- Run-time state of one of your Programs: id, charges, maxCharges, fill, stage, stageTicksLeft, on.
function R.state(view, id)
  local list = view.self.programs
  for i = 1, #list do
    if list[i].id == id then return list[i] end
  end
  return nil
end

--- resources.charges(view, id) -> number
--- Charges of one of your Programs; 0 if you do not have it.
function R.charges(view, id)
  local s = R.state(view, id)
  return s and s.charges or 0
end

--- resources.affordable(view, id) -> boolean
--- True if your Bandwidth, Energy and Integrity cover one use (Integrity paid as a cost cannot kill you).
function R.affordable(view, id)
  local def = definition(view, id)
  if not def then return false end
  local cost = programs.cost(def)
  local me = view.self
  return me.bandwidth >= cost.bandwidth and me.energy >= cost.energy and (cost.integrity == 0 or me.integrity > cost.integrity)
end

--- resources.ready(view, id) -> boolean
--- True if a cast of this Program sent now can be expected to go through: you have it, you are alive, not
--- stunned and not in the middle of another cast, and a charge and the cost are there. A pending recast stage
--- counts as ready without a charge.
function R.ready(view, id)
  local me = view.self
  if not me.alive or me.disabled or me.casting then return false end
  local s = R.state(view, id)
  if not s then return false end
  if s.stage > 0 then return true end
  return s.charges >= 1 and R.affordable(view, id)
end

--- resources.uses(view, id) -> number
--- How many casts in a row your charges and pools allow right now.
function R.uses(view, id)
  local def = definition(view, id)
  local s = R.state(view, id)
  if not def or not s then return 0 end
  local cost = programs.cost(def)
  local me = view.self
  local n = s.charges
  if cost.bandwidth > 0 then n = math.min(n, floor(me.bandwidth / cost.bandwidth)) end
  if cost.energy > 0 then n = math.min(n, floor(me.energy / cost.energy)) end
  if cost.integrity > 0 then n = math.min(n, floor((me.integrity - 1) / cost.integrity)) end
  return n
end

--- resources.seconds_to_charge(view, id) -> seconds
--- Seconds until the next charge from the Program's time source: 0 if a charge is there, math.huge if time
--- does not recharge it or you do not have it.
function R.seconds_to_charge(view, id)
  local def = definition(view, id)
  local s = R.state(view, id)
  if not def or not s then return huge end
  if s.charges >= 1 then return 0 end
  local seconds = programs.recharge_seconds(def)
  if not seconds then return huge end
  return (1 - s.fill) * seconds
end

--- resources.share(view) -> number
--- Your Integrity as a share of its maximum, 0 to 1.
function R.share(view)
  local me = view.self
  return me.maxIntegrity > 0 and me.integrity / me.maxIntegrity or 0
end

--- resources.bandwidth_share(view) -> number
--- Your Bandwidth as a share of its maximum, 0 to 1.
function R.bandwidth_share(view)
  local me = view.self
  return me.maxBandwidth > 0 and me.bandwidth / me.maxBandwidth or 0
end

--- resources.keeps(view, id, reserve) -> boolean
--- True if casting this Program leaves at least `reserve` Bandwidth and `reserve` Energy (each as far as the
--- Program costs it): for keeping an escape or a shield castable.
function R.keeps(view, id, reserve)
  local def = definition(view, id)
  if not def then return false end
  local cost = programs.cost(def)
  local me = view.self
  if cost.bandwidth > 0 and me.bandwidth - cost.bandwidth < reserve then return false end
  if cost.energy > 0 and me.energy - cost.energy < reserve then return false end
  return true
end

return R
