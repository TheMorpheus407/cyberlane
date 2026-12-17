-- Mire's Programs: ground that slows and hurts, and a push around the caster. Effects a walking target leaves
-- quickly, and Drones never leave.
local kit = {}

local function every(seconds)
  return { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = seconds } } }
end

-- A circle that lands after 0.4 seconds and leaves a zone for three: damage and a slow on every pulse.
kit.mire = {
  id = "mire",
  name = "Mire",
  root = {
    block = "act.active",
    charges = every(10),
    cost = { block = "res.cost", bandwidth = 50 },
    ["do"] = {
      {
        block = "del.circle", range = 11, radius = 2.6, delay = 0.4,
        atPoint = {
          {
            block = "wld.zone", radius = 2.6, seconds = 3, interval = 0.5,
            effects = { { block = "dmg.direct", amount = { flat = 8, compute = 0.1 } }, { block = "cc.slow", pct = 0.3, seconds = 0.75 } },
          },
        },
      },
    },
  },
}

-- Damage and a three-metre push to everything within 3.5 metres.
kit.pulse = {
  id = "pulse",
  name = "Pulse",
  root = {
    block = "act.active",
    charges = every(15),
    cost = { block = "res.cost", bandwidth = 40 },
    ["do"] = {
      { block = "del.nova", radius = 3.5, effects = { { block = "dmg.direct", amount = { flat = 40, compute = 0.4 } }, { block = "cc.knockback", distance = 2 } } },
    },
  },
}

return kit
