-- Bulwark: the front line.
--
-- Integrity, Plating, a shield and a heal. It steps into a tower's range earlier than the others and stays
-- longer, so that the tower shoots at something that can take it. The shield goes up when it is hurt and
-- under fire, or the moment a tower turns on it; the heal when it is down to six tenths.
--
-- It rarely leaves: it retreats later than the others and returns sooner.
local cl = require("cyberlane")
local pilot = require("common.pilot")
local uplink = require("common.uplink")
local resources = require("cyberlane.resources")
local kit = require("kit")

return pilot.fly({
  name = "bulwark",
  programs = kit, -- the Programs an order of content/scripts/orders.json may name
  opening = {
    { program = kit.bulwark },
    { augment = "integrity" },
    { program = uplink },
    { program = kit.patch },
    { augment = "plating" },
  },
  cycle = { "integrity", "weapon", "plating", "integrity", "firewall", "weapon" },
  kit = {
    { id = "bulwark", use = "shield", below = 0.85 },
    { id = "patch", use = "heal", below = 0.6 },
  },
  style = { retreat_at = { 0.2, 0.28 }, return_at = 0.8, siege_seconds = 5, standoff = { 2, 3 }, aggression = { 1.1, 1.3 } },
  -- A tower that turns on me is the best moment for the shield, whatever my Integrity.
  think = function(bot, view)
    local me = view.self
    for _, t in ipairs(bot.scene.enemy_towers) do
      if t.targetId == me.id and resources.ready(view, "bulwark") then return cl.cast("bulwark") end
    end
    return false
  end,
})
