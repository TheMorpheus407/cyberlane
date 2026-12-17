-- Baseline: no Programs at all.
--
-- Augments in the order the default bots buy them, and everything the pilot does without a single cast: last
-- hits by forecast, denies, orbwalking, a place behind the wave, sieges, the walk home. It dodges only what
-- would cost it a good part of a fight. This is the yardstick: a build with Programs has to beat it to be
-- worth its Credits.
local pilot = require("common.pilot")

return pilot.fly({
  name = "baseline",
  opening = {},
  kit = {},
})
