-- Stinger's Programs: two Daemons that ride on basic attacks, and a fire rate buff to feed them.
local kit = {}

-- Extra damage on every basic attack that lands on an enemy.
kit.sting = {
  id = "sting",
  name = "Sting",
  root = {
    block = "act.passive",
    trigger = { block = "trg.on_attack_hit", effects = { { block = "dmg.direct", amount = { flat = 12, weaponPower = 0.12 } } } },
  },
}

-- Every third hit on an Operative or a camp member takes five percent of its maximum Integrity, past all defences.
kit.third = {
  id = "third",
  name = "Third Strike",
  root = {
    block = "act.passive",
    trigger = {
      block = "trg.on_attack_hit", every = 3, affects = { "operative", "neutral" },
      effects = { { block = "dmg.direct", type = "override", pctOf = "max", pct = 0.05 } },
    },
  },
}

-- Four seconds of 0.6 more attacks per second.
kit.quicken = {
  id = "quicken",
  name = "Quicken",
  root = {
    block = "act.active",
    charges = { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = 14 } } },
    cost = { block = "res.cost", energy = 40 },
    ["do"] = { { block = "st.buff", stat = "fireRate", amount = 0.6, seconds = 4 } },
  },
}

return kit
