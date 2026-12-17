-- Ram: the structure breaker.
--
-- A match ends when a Core falls, and Cores fall to basic attacks. This bot buys Weapon Power and Fire Rate,
-- puts the Ram on its attacks whenever it shoots at a structure, an Operative or a camp, and goes for the
-- lane's objective earlier than the others: it accepts five seconds of a defended tower's fire where they want
-- eight, and raises the Aegis the moment the tower turns on it. The Stride gets it out when it is time to go.
--
-- It does not deny: every attack it has belongs to the wave in front of the tower, or to the tower.
local cl = require("cyberlane")
local pilot = require("common.pilot")
local uplink = require("common.uplink")
local resources = require("cyberlane.resources")
local kit = require("kit")

return pilot.fly({
  name = "ram",
  programs = kit, -- the Programs an order of content/scripts/orders.json may name
  opening = {
    { program = kit.ram },
    { augment = "weapon" },
    { program = uplink },
    { program = kit.aegis },
    { augment = "fireRate" },
    { augment = "integrity" },
    { program = kit.stride },
  },
  cycle = { "weapon", "fireRate", "integrity", "weapon", "plating", "fireRate" },
  kit = {
    { id = "ram", use = "buff" },
    { id = "aegis", use = "shield", below = 0.7 },
    { id = "stride", use = "escape" },
  },
  style = { deny = false, siege_seconds = 5, standoff = { 2.5, 3.5 }, retreat_at = { 0.22, 0.32 } },
  think = function(bot, view)
    local me = view.self
    for _, t in ipairs(bot.scene.enemy_towers) do
      if t.targetId == me.id and resources.ready(view, "aegis") then return cl.cast("aegis") end
    end
    return false
  end,
})
