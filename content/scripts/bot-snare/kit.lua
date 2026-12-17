-- Snare's Programs: a skillshot that roots, and a heavy skillshot for the target that cannot walk.
--
-- Both are line shots, the cheap delivery. Alone, each of them is dodged by anyone who reacts. Together the
-- second one cannot be: control raises the value of every skillshot in the same build, and the price of this
-- build says so.
local kit = {}

local function every(seconds)
  return { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = seconds } } }
end

-- A wide, fairly fast shot that roots the first unit it hits for 1.4 seconds.
kit.snare = {
  id = "snare",
  name = "Snare",
  root = {
    block = "act.active",
    castTime = 0.15,
    charges = every(10),
    cost = { block = "res.cost", bandwidth = 40 },
    ["do"] = {
      {
        block = "del.line", range = 11, width = 1.6, speed = 24, affects = { "operative" },
        onHit = { { block = "cc.root", seconds = 1.4 }, { block = "dmg.direct", amount = { flat = 30, compute = 0.2 } } },
      },
    },
  },
}

-- The damage: narrow, fast, with a wind-up that a rooted target cannot use.
kit.spear = {
  id = "spear",
  name = "Spear",
  root = {
    block = "act.active",
    castTime = 0.25,
    charges = every(8),
    cost = { block = "res.cost", bandwidth = 50 },
    ["do"] = {
      { block = "del.line", range = 13, width = 1.2, speed = 30, affects = { "operative" }, onHit = { { block = "dmg.direct", amount = { flat = 130, compute = 0.9 } } } },
    },
  },
}

return kit
