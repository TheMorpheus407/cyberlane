-- Needle: skillshot poke.
--
-- Two line shots from range. A skillshot is the cheap delivery because a target that reacts in time walks out
-- of it; so this bot leads its shots by the target's walk, and fires the fast one at a walking target only
-- from inside the distance at which stepping aside no longer works (`sure`). A target that stands, casts or is
-- held gets it from anywhere. The slow piercing one also goes into Drone waves while Bandwidth is plentiful.
--
-- Late in the match it swaps the Needle for the Bodkin, a heavier shot, once build and purse are worth it.
local pilot = require("common.pilot")
local uplink = require("common.uplink")
local shop = require("cyberlane.shop")
local kit = require("kit")

return pilot.fly({
  name = "needle",
  programs = kit, -- the Programs an order of content/scripts/orders.json may name
  opening = {
    { program = kit.needle },
    { program = uplink },
    { augment = "compute" },
    { program = kit.lance },
    { augment = "compute" },
    { augment = "integrity" },
    -- Late: swap the Needle for the Bodkin once build and purse together are worth 7000 Credits.
    {
      replace = "needle",
      program = kit.bodkin,
      when = function(view, build)
        return shop.has_program(build, "needle") and view.self.buildPrice + view.self.credits >= 7000
      end,
    },
  },
  cycle = { "compute", "integrity", "compute", "bandwidth", "weapon", "plating" },
  kit = {
    { id = "needle", use = "shot", sure = true },
    { id = "bodkin", use = "shot", sure = true },
    { id = "lance", use = "shot", farm = true },
  },
  style = { standoff = { 4, 5.5 } },
})
