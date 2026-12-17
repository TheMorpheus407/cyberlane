-- Generic: the bot for a build nobody wrote a script for.
--
-- The build comes as a parameter of the package (init.params.build): `opening`, a list of purchases in order,
-- each { augment = id } or { program = definition }, and `plans`, one or more Augment orders to keep buying
-- from afterwards. Everything else is read from the definitions (common/generic.lua): what a cast must name,
-- how far it reaches, what it does, what it costs. On top of that it is the same player as the other example
-- bots: last hits by forecast, denies where they pay, dodging what is worth dodging, the walk home.
--
-- The league uses it to measure a build instead of a script: `gen:<build>` in
-- `node packages/league/src/cli/scripts.ts` puts this package on a seat with that build. Without a build it
-- buys Augments only.
local cl = require("cyberlane")
local pilot = require("common.pilot")
local generic = require("common.generic")

local build = cl.init.params.build or {}
local opening = {}
for _, step in ipairs(build.opening or {}) do
  if step.program then
    opening[#opening + 1] = { program = step.program }
  elseif step.augment then
    opening[#opening + 1] = { augment = step.augment }
  end
end
local cycles = {}
for _, plan in ipairs(build.plans or {}) do
  if #plan > 0 then cycles[#cycles + 1] = plan end
end

-- Variants for measuring single habits (params.variant, joined with "+"): "noflee" casts nothing on the way
-- home, "nostyle" plays every build with the pilot's default style.
local off = pilot.words(cl.init.params.variant)

return pilot.fly({
  name = build.name or "generic",
  opening = opening,
  cycles = #cycles > 0 and cycles or nil,
  kit = {},
  style = build.style or (not off.nostyle and generic.style(opening) or nil),
  think = generic.cast,
  escape = not off.noflee and generic.escape or nil,
})
