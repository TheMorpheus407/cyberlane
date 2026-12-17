-- Mire: zone control.
--
-- The Mire is thrown where an enemy Operative will be when it lands, and into Drone waves while Bandwidth is
-- plentiful: Drones do not walk out of a zone, which makes this the build that clears waves. The Pulse is for
-- whoever comes close: damage, and two metres of distance.
--
-- Its build order is a plain list. Two cleverer versions were tried and measured against the TypeScript bot
-- this one was ported from: buying a smaller Mire while poor, and swapping the Mire for a larger zone late in
-- the match. Both cost matches, so neither is here. A price quote says what something costs, not what it is worth.
local pilot = require("common.pilot")
local uplink = require("common.uplink")
local kit = require("kit")

return pilot.fly({
  name = "mire",
  programs = kit, -- the Programs an order of content/scripts/orders.json may name
  opening = {
    { program = kit.pulse },
    { program = uplink },
    { augment = "compute" },
    { program = kit.mire },
    { augment = "integrity" },
  },
  cycle = { "compute", "integrity", "compute", "bandwidth", "plating", "weapon" },
  kit = {
    { id = "pulse", use = "nova" },
    { id = "mire", use = "circle", farm = true },
  },
})
