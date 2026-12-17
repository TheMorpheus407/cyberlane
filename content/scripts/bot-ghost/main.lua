-- Ghost: no Programs, and nothing that can be dodged ever hits it.
--
-- It buys Augments like the baseline. What makes it different is one number: it dodges everything it can see
-- coming, whatever the hit would cost (`dodge = 0`), where the other bots take a scratch rather than give up
-- an attack. Against a build of skillshots that is a great deal; against casts on a unit it is nothing. This is
-- the reference opponent the price function has in mind when it prices a delivery by how much of it a
-- reacting target cannot leave.
--
-- It also shows the cost of always dodging: every step aside is a step away from a last hit or a shot.
local pilot = require("common.pilot")

return pilot.fly({
  name = "ghost",
  opening = {},
  kit = {},
  -- dodge_cost = 0: no hit is too small to dodge. That is what makes it the reference opponent, and what a
  -- stream of small shots exploits.
  style = { dodge = 0, dodge_cost = 0, standoff = { 4, 5.5 } },
})
