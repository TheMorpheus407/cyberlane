-- Ram's Programs: everything for the one thing that ends a match, which is structures falling.
local kit = {}

local function every(seconds)
  return { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = seconds } } }
end

-- The next three basic attacks within six seconds carry extra Kinetic damage. It rides on the attack, so it
-- lands where attacks land: on structures too (at the reduced rate every Program has against them).
kit.ram = {
  id = "ram",
  name = "Ram",
  root = {
    block = "act.active",
    charges = every(16),
    cost = { block = "res.cost", energy = 40 },
    ["do"] = {
      { block = "del.attack", count = 3, window = 6, onHit = { { block = "dmg.direct", type = "kinetic", amount = { flat = 25, weaponPower = 0.3 } } } },
    },
  },
}

-- A shield for the seconds a tower shoots at the bot instead of its Drones.
kit.aegis = {
  id = "aegis",
  name = "Aegis",
  root = {
    block = "act.active",
    charges = every(13),
    cost = { block = "res.cost", bandwidth = 40 },
    ["do"] = { { block = "def.shield", amount = { flat = 90, maxIntegrity = 0.1 }, seconds = 4 } },
  },
}

-- Three seconds of walking faster: to the next tower, or away from the one that was too much.
kit.stride = {
  id = "stride",
  name = "Stride",
  root = {
    block = "act.active",
    charges = every(16),
    cost = { block = "res.cost", energy = 30 },
    ["do"] = { { block = "mob.haste", pct = 0.4, seconds = 3 } },
  },
}

return kit
