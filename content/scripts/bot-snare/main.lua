-- Snare: the combo bot.
--
-- Control, then a skillshot into the target that cannot walk. The Snare is a skillshot itself, so it is thrown
-- only where it will not be dodged: from inside the distance at which stepping aside no longer works, or at a
-- target that is standing, casting or already held. The Spear follows the moment the view shows the root, and
-- it arrives well inside it. Somebody else's stun or root does as well: the Spear goes into any held enemy.
--
-- The whole combo is five lines of require("cyberlane.combo"); the rest of this file is when to start it.
local cl = require("cyberlane")
local combo = require("cyberlane.combo")
local geo = require("cyberlane.geometry")
local programs = require("cyberlane.programs")
local resources = require("cyberlane.resources")
local pilot = require("common.pilot")
local tactics = require("common.tactics")
local uplink = require("common.uplink")
local kit = require("kit")

local sequence = combo.new({
  { program = "snare" },
  { program = "spear", needs = "held", confirm = true },
})

local function think(bot, view)
  local me = view.self
  if sequence:active() then
    return sequence:step(view, bot.tracker) == "cast"
  end
  local snare, spear = cl.program("snare"), cl.program("spear")
  for _, foe in ipairs(bot.scene.enemy_ops) do
    local held = combo.hold_ticks(foe) > 0
    if held and spear and resources.ready(view, "spear") and geo.gap(me, foe) <= programs.cast_range(spear) then
      -- Held by somebody else, or by a Snare of mine from before: straight to the Spear.
      sequence:start(foe, 2)
      return sequence:step(view, bot.tracker) == "cast"
    end
    if not held and snare and resources.ready(view, "snare") and geo.gap(me, foe) <= programs.cast_range(snare) * 0.92 then
      -- Open only where the Snare lands for certain, and only with the Spear ready behind it.
      local line = programs.find(snare, "del.line")
      local facts = { speed = line.speed, width = line.width, windup = programs.cast_time(snare) }
      local sure = foe.disabled or foe.rooted or foe.casting or geo.between(me, foe) <= tactics.safe_distance(bot, facts, foe)
      if sure and (not spear or resources.ready(view, "spear")) then
        sequence:start(foe)
        return sequence:step(view, bot.tracker) == "cast"
      end
    end
  end
  return false
end

return pilot.fly({
  name = "snare",
  programs = kit, -- the Programs an order of content/scripts/orders.json may name
  opening = {
    { program = kit.spear },
    { program = uplink },
    { program = kit.snare },
    { augment = "compute" },
    { augment = "integrity" },
    { augment = "compute" },
  },
  cycle = { "compute", "integrity", "bandwidth", "compute", "plating", "weapon" },
  kit = {},
  -- On the way home there is no combo to set up: each shot alone, from where it cannot be dodged.
  retreat_kit = {
    { id = "snare", use = "shot", sure = true },
    { id = "spear", use = "shot", sure = true },
  },
  think = think,
  style = { standoff = { 3.5, 5 } },
})
