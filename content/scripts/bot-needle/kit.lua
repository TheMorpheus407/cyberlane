-- Needle's Programs: two line skillshots. Cheap delivery that a reacting target walks out of at range, and
-- that cannot be walked out of from close up.
local kit = {}

local function every(seconds)
  return { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = seconds } } }
end

-- Fast and narrow, every six seconds.
kit.needle = {
  id = "needle",
  name = "Needle",
  root = {
    block = "act.active",
    castTime = 0.1,
    charges = every(6),
    cost = { block = "res.cost", bandwidth = 25 },
    ["do"] = {
      { block = "del.line", range = 13, width = 1.2, speed = 26, onHit = { { block = "dmg.direct", amount = { flat = 60, compute = 0.6 } } } },
    },
  },
}

-- Slower, wider, pierces up to six units and slows: for waves, and for whoever stands behind them.
kit.lance = {
  id = "lance",
  name = "Lance",
  root = {
    block = "act.active",
    castTime = 0.2,
    charges = every(9),
    cost = { block = "res.cost", bandwidth = 45 },
    ["do"] = {
      {
        block = "del.line", range = 14, width = 1.6, speed = 22,
        hit = { block = "hit.pierce", max = 6, falloff = 0.85 },
        onHit = { { block = "dmg.direct", amount = { flat = 60, compute = 0.5 } }, { block = "cc.slow", pct = 0.3, seconds = 1.5 } },
      },
    },
  },
}

-- The Needle of the late game: bought as a replacement once the match is rich enough (see main.lua).
kit.bodkin = {
  id = "bodkin",
  name = "Bodkin",
  root = {
    block = "act.active",
    castTime = 0.1,
    charges = every(5),
    cost = { block = "res.cost", bandwidth = 35 },
    ["do"] = {
      { block = "del.line", range = 14, width = 1.2, speed = 30, onHit = { { block = "dmg.direct", amount = { flat = 110, compute = 0.8 } } } },
    },
  },
}

return kit
