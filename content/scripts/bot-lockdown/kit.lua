-- Lockdown's Programs: both are cast on a unit. Nothing to aim and nothing to dodge, and priced as the
-- expensive case for exactly that reason.
local kit = {}

local function every(seconds)
  return { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = seconds } } }
end

-- A short stun and a little damage.
kit.lock = {
  id = "lock",
  name = "Lock",
  root = {
    block = "act.active",
    charges = every(30),
    cost = { block = "res.cost", bandwidth = 90 },
    ["do"] = {
      { block = "del.target_enemy", range = 8, affects = { "operative" }, effects = { { block = "cc.stun", seconds = 0.8 }, { block = "dmg.direct", amount = 10 } } },
    },
  },
}

-- The Lock of the late game: a longer hold.
kit.clamp = {
  id = "clamp",
  name = "Clamp",
  root = {
    block = "act.active",
    charges = every(12),
    cost = { block = "res.cost", bandwidth = 60 },
    ["do"] = {
      { block = "del.target_enemy", range = 8, affects = { "operative" }, effects = { { block = "cc.stun", seconds = 1.5 }, { block = "dmg.direct", amount = 40 } } },
    },
  },
}

-- The damage.
kit.spike = {
  id = "spike",
  name = "Spike",
  root = {
    block = "act.active",
    charges = every(8),
    cost = { block = "res.cost", bandwidth = 45 },
    ["do"] = {
      { block = "del.target_enemy", range = 8, affects = { "operative" }, effects = { { block = "dmg.direct", amount = { flat = 115, compute = 0.8 } } } },
    },
  },
}

return kit
