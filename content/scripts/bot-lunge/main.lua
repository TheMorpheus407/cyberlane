-- Lunge: the dash assassin.
--
-- It waits at the wave like everybody else until an enemy Operative is weaker than it is. Then: Lunge onto
-- the target, basic attacks, Finish as soon as the target is at four tenths, and Slip toward the own base if
-- the fight turns. The Slip is also its dodge: a wind-up it cannot walk out of in time, it dashes out of.
--
-- Energy pays for all three, so it keeps enough for the way out: no Lunge without the Energy for a Slip after it.
local cl = require("cyberlane")
local dodge = require("cyberlane.dodge")
local pilot = require("common.pilot")
local uplink = require("common.uplink")
local programs = require("cyberlane.programs")
local resources = require("cyberlane.resources")
local kit = require("kit")

return pilot.fly({
  name = "lunge",
  programs = kit, -- the Programs an order of content/scripts/orders.json may name
  opening = {
    { program = kit.lunge },
    { augment = "weapon" },
    { program = uplink },
    { program = kit.finish },
    { program = kit.slip },
  },
  cycle = { "weapon", "weapon", "integrity", "mobility", "weapon", "fireRate" },
  kit = {
    { id = "finish", use = "target", below = 0.4 },
    {
      id = "lunge", use = "gapclose",
      -- Keep the way out: once the Slip is owned, only jump with the Energy for it left over.
      when = function(bot, view)
        if not cl.program("slip") then return true end
        return view.self.energy >= programs.cost(cl.program("lunge")).energy + programs.cost(cl.program("slip")).energy
      end,
    },
    { id = "slip", use = "escape" },
  },
  style = { aggression = { 1.15, 1.4 }, standoff = { 3, 4 } },
  -- What walking cannot dodge, the Slip can: sideways out of a shot or an area that would hit hard.
  think = function(bot, view)
    if not bot.dodger or bot.dodger.reason ~= "cannot" or not resources.ready(view, "slip") then return false end
    for _, threat in ipairs(bot.dodger.serious) do
      if dodge.will_hit(view, threat) and threat.value >= 60 then
        -- Straight to the side of a shot's path, away from the centre of an area.
        local me = view.self
        local dx, dy
        if threat.shape == "strip" or threat.shape == "rect" then
          dx, dy = -threat.uy, threat.ux
          if (me.x - threat.x) * dx + (me.y - threat.y) * dy < 0 then dx, dy = -dx, -dy end
        else
          dx, dy = me.x - threat.x, me.y - threat.y
        end
        if dx * dx + dy * dy > 1e-6 then return cl.cast_direction("slip", dx, dy) end
      end
    end
    return false
  end,
})
