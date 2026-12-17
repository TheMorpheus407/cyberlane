-- The Programs this build order buys. A Program definition is a table of blocks, exactly as the game's Program
-- editor writes it; docs/design/programs-reference.md lists every block with its parameters.
local kit = {}

local function every(seconds)
  return { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = seconds } } }
end

-- A line skillshot: cheap, and a target that reacts in time walks out of it.
kit.bolt = {
  id = "bolt",
  name = "Bolt",
  root = {
    block = "act.active",
    castTime = 0.15,
    charges = every(8),
    cost = { block = "res.cost", bandwidth = 30 },
    ["do"] = {
      { block = "del.line", range = 10, width = 0.8, speed = 20, onHit = { { block = "dmg.direct", amount = { flat = 65, compute = 0.6 } } } },
    },
  },
}

-- The same hit as a cast on a unit: it cannot be dodged, and the price knows it.
kit.bolt_targeted = {
  id = "bolt",
  name = "Bolt",
  root = {
    block = "act.active",
    castTime = 0.15,
    charges = every(8),
    cost = { block = "res.cost", bandwidth = 30 },
    ["do"] = {
      { block = "del.target_enemy", range = 10, effects = { { block = "dmg.direct", amount = { flat = 65, compute = 0.6 } } } },
    },
  },
}

-- The late version: more damage and a slow. Bought as a replacement once the match is rich enough.
kit.heavy_bolt = {
  id = "heavybolt",
  name = "Heavy Bolt",
  root = {
    block = "act.active",
    castTime = 0.15,
    charges = every(6),
    cost = { block = "res.cost", bandwidth = 45 },
    ["do"] = {
      {
        block = "del.line", range = 13, width = 1.4, speed = 28,
        onHit = { { block = "dmg.direct", amount = { flat = 120, compute = 0.9 } }, { block = "cc.slow", pct = 0.3, seconds = 1.5 } },
      },
    },
  },
}

-- A piercing shot for Drone waves. Its range is decided at the counter (see main.lua).
kit.rake = {
  id = "rake",
  name = "Rake",
  root = {
    block = "act.active",
    castTime = 0.2,
    charges = every(9),
    cost = { block = "res.cost", bandwidth = 45 },
    ["do"] = {
      {
        block = "del.line", range = 14, width = 1.6, speed = 22,
        hit = { block = "hit.pierce", max = 6, falloff = 0.85 },
        onHit = { { block = "dmg.direct", amount = { flat = 60, compute = 0.5 } } },
      },
    },
  },
}

-- The way home: five seconds of standing still, then a teleport to the base. Any damage ends it.
kit.uplink = {
  id = "uplink",
  name = "Uplink",
  root = { block = "act.channel", seconds = 4, breaksOnDamage = true, charges = every(40), onComplete = { { block = "mob.teleport", to = "base" } } },
}

return kit
