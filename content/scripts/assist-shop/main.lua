-- Assist: shopping. You play; whenever a purchase is possible (you stand in your base, or you are waiting
-- for a respawn) this script buys the next steps of its build order.
--
-- Level "base": the only commands it may send are price quotes and purchases, and the rules core accepts a
-- purchase only where a hand could make one.
--
-- There is no price list in this game. A build has one price over everything in it, and a purchase costs the
-- difference between the new build's price and the old one's. So a build order that wants to be clever asks
-- before it buys. Three of the steps below do:
--
--   * Bolt is bought as a cast on a unit if that costs at most 400 Credits more than the skillshot.
--   * Rake is bought with the longest range that the Credits at hand pay for.
--   * Bolt is swapped for Heavy Bolt once build and purse together are worth 6000 Credits.
--
-- The rest is a plain list, and after it Augments round and round.
local shop = require("cyberlane.shop")
local retreat = require("cyberlane.retreat")
local kit = require("kit")

local TARGETED_MAY_COST = 400
local REBUILD_AT = 6000

local OPENING = {
  {
    -- "Buy the targeted variant if it costs less than X more."
    provides = "bolt",
    choose = function(view, build)
      local _, cost, chosen = shop.prefer(view, shop.with_program(build, kit.bolt), shop.with_program(build, kit.bolt_targeted), TARGETED_MAY_COST)
      return { program = chosen == "better" and cost <= view.self.credits and kit.bolt_targeted or kit.bolt }
    end,
  },
  -- Taken out in on_start where every Operative holds an Uplink from the start (retreat.innate_uplink).
  { program = kit.uplink },
  { augment = "compute" },
  {
    -- "Reduce the range until piercing is affordable." Not below 8 m: then it waits for more Credits.
    provides = "rake",
    choose = function(view, build)
      local _, range = shop.fit(view, function(metres)
        return shop.with_program(build, shop.tune(kit.rake, "del.line", "range", metres))
      end, { 14, 12, 10, 8 })
      if range then return { program = shop.tune(kit.rake, "del.line", "range", range) } end
      return nil
    end,
  },
  { augment = "integrity" },
  { augment = "compute" },
  {
    -- "Rebuild this Program once the build crosses a Credit threshold."
    replace = "bolt",
    program = kit.heavy_bolt,
    when = function(view, build)
      return shop.has_program(build, "bolt") and view.self.buildPrice + view.self.credits >= REBUILD_AT
    end,
  },
}

local planner

function on_start()
  -- Nobody buys what everybody has: with an innate Uplink the step would be a purchase of nothing, sent again and
  -- again.
  local opening = {}
  for _, step in ipairs(OPENING) do
    if not (retreat.innate_uplink() and step.program == kit.uplink) then opening[#opening + 1] = step end
  end
  planner = shop.new({ opening = opening, cycle = { "compute", "integrity", "bandwidth", "plating", "weapon" } })
end

function on_window(view)
  if planner and view.self.canShop then planner:buy(view) end
end
