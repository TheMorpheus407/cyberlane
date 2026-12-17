-- Lockdown: targeted burst.
--
-- A stun on a unit, then the damage on a unit, then basic attacks into a target that stands still during the
-- stun. The Spike goes out in the window after the Lock; both are instant, so the order is all there is to
-- the combo. Outside its eight metres of cast range this bot is the baseline with an Uplink.
--
-- At the counter it asks one question, late in the match: is the longer stun worth its price? The Lock is
-- swapped for the Clamp (1.5 seconds) if that costs at most 900 Credits on top of the build it has.
local pilot = require("common.pilot")
local uplink = require("common.uplink")
local shop = require("cyberlane.shop")
local kit = require("kit")

return pilot.fly({
  name = "lockdown",
  -- The first Lock completes the combo, so a trip is useful as soon as the bot can buy it.
  style = { shop_at = 1000, shop_factor = 1 },
  programs = kit, -- the Programs an order of content/scripts/orders.json may name
  opening = {
    { program = kit.spike },
    { program = uplink },
    { program = kit.lock },
    { augment = "compute" },
    { augment = "integrity" },
    {
      replace = "lock",
      program = kit.clamp,
      when = function(view, build)
        if not shop.has_program(build, "lock") or view.self.buildPrice < 5000 then return false end
        local cost = shop.cost(view, shop.with_program(shop.without_program(build, "lock"), kit.clamp))
        return cost ~= nil and cost <= 900
      end,
    },
  },
  cycle = { "compute", "integrity", "compute", "weapon", "plating", "bandwidth" },
  kit = {
    { id = "lock", use = "target" },
    { id = "clamp", use = "target" },
    { id = "spike", use = "target" },
  },
})
