-- Bulwark's Programs: a shield and a heal. Reactive defences are priced as if they were always used in time,
-- so using them in time is the whole job.
local kit = {}

local function every(seconds)
  return { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = seconds } } }
end

-- Four seconds of extra Integrity that takes damage first.
kit.bulwark = {
  id = "bulwark",
  name = "Bulwark",
  root = {
    block = "act.active",
    charges = every(12),
    cost = { block = "res.cost", bandwidth = 40 },
    ["do"] = { { block = "def.shield", amount = { flat = 60, maxIntegrity = 0.08 }, seconds = 4 } },
  },
}

-- Integrity back over three seconds.
kit.patch = {
  id = "patch",
  name = "Patch",
  root = {
    block = "act.active",
    charges = every(14),
    cost = { block = "res.cost", bandwidth = 50 },
    ["do"] = { { block = "def.heal", amount = { flat = 60, maxIntegrity = 0.1 }, seconds = 3 } },
  },
}

return kit
