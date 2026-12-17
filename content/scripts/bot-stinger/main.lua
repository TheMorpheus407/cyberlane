-- Stinger: the on-hit carrier.
--
-- Its damage is its basic attack: two Daemons ride on every hit, and Fire Rate multiplies both. So this bot is
-- the orbwalker played straight: the attack order goes out one window before the attack is ready, and never
-- late. Quicken goes on when it starts shooting at something that is not a Drone.
--
-- The Third Strike is bought when it is the cheaper of the two next steps: the price of an on-hit Daemon grows
-- with the Fire Rate already owned, so the order of the two purchases is decided by a quote.
local pilot = require("common.pilot")
local uplink = require("common.uplink")
local shop = require("cyberlane.shop")
local kit = require("kit")

return pilot.fly({
  name = "stinger",
  programs = kit, -- the Programs an order of content/scripts/orders.json may name
  opening = {
    { program = kit.sting },
    { augment = "integrity" },
    { program = uplink },
    {
      -- Fire Rate first or the Third Strike first: whichever is cheaper on top of what is owned now.
      provides = "third",
      choose = function(view, build)
        local rate = shop.with_augment(build, "fireRate")
        local third = shop.with_program(build, kit.third)
        local _, _, index = shop.cheapest(view, { rate, third })
        if index == 1 and (build.augments.fireRate or 0) < 2 then return { augment = "fireRate" } end
        return { program = kit.third }
      end,
    },
    { augment = "fireRate" },
    { augment = "integrity" },
    { program = kit.quicken },
  },
  cycle = { "fireRate", "weapon", "integrity", "fireRate", "plating", "weapon" },
  kit = {
    { id = "quicken", use = "buff" },
  },
  style = { aggression = { 1.1, 1.35 } },
})
