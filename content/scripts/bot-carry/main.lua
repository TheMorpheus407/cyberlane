-- Carry: no Programs, and every Credit goes into the weapon.
--
-- Weapon Power and Fire Rate, round and round; nothing for staying alive. What it has instead is distance: it
-- stands further behind its Drones than the other bots, steps back to the edge of its attack range between two
-- shots at an enemy Operative (kiting), and goes home earlier, because a carry that trades Integrity loses the
-- only thing that protects it. In a long match it out-shoots every build that spent on Programs; a build that
-- reaches it (a dash, a root, a stun) or outlasts its first clips beats it. That is the style: it is meant to
-- be one way to play among several, with clear answers to it.
--
-- The purchase order is free within the weapon's Augments (common/orders.lua); the cycle below is the one the
-- script was written with.
local pilot = require("common.pilot")

return pilot.fly({
  name = "carry",
  opening = {},
  kit = {},
  cycle = { "weapon", "fireRate", "weapon", "fireRate", "attackRange", "critChance" },
  style = { kite = 1.0, standoff = { 4.5, 6 }, retreat_at = { 0.4, 0.5 }, aggression = { 0.9, 1.1 }, deny = false },
})
