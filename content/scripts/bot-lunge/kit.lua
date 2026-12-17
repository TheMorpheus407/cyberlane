-- Lunge's Programs: a dash onto a unit, a finisher, and a dash out. Mobility is priced as a defence; this
-- build uses it as an attack first.
local kit = {}

local function every(seconds)
  return { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = seconds } } }
end

-- Dash to an enemy Operative within nine metres and hit it.
kit.lunge = {
  id = "lunge",
  name = "Lunge",
  root = {
    block = "act.active",
    charges = every(13),
    cost = { block = "res.cost", energy = 50 },
    ["do"] = {
      {
        block = "del.target_enemy", range = 7, affects = { "operative" },
        effects = { { block = "mob.dash", distance = 7, speed = 40, toward = "target" }, { block = "dmg.direct", type = "kinetic", amount = { flat = 15, weaponPower = 0.6 } } },
      },
    },
  },
}

-- A heavy hit on a target at or below four tenths of its Integrity, a light one above.
kit.finish = {
  id = "finish",
  name = "Finish",
  root = {
    block = "act.active",
    charges = every(10),
    cost = { block = "res.cost", energy = 30 },
    ["do"] = {
      {
        block = "del.target_enemy", range = 6, affects = { "operative" },
        effects = {
          {
            block = "cnd.hp", below = 0.4,
            ["then"] = { { block = "dmg.direct", type = "kinetic", amount = { flat = 140, weaponPower = 1 } } },
            ["else"] = { { block = "dmg.direct", type = "kinetic", amount = 40 } },
          },
        },
      },
    },
  },
}

-- Seven metres toward wherever it is aimed.
kit.slip = {
  id = "slip",
  name = "Slip",
  root = {
    block = "act.active",
    charges = every(14),
    cost = { block = "res.cost", energy = 40 },
    ["do"] = { { block = "mob.dash", distance = 7, speed = 35 } },
  },
}

return kit
