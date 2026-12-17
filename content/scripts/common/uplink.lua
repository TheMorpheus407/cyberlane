-- The Uplink: five seconds of standing still, then a teleport to the base. Any damage ends the channel, which
-- is what keeps it cheap. Every example bot that buys Programs buys this one early.
return {
  id = "uplink",
  name = "Uplink",
  root = {
    block = "act.channel",
    seconds = 4,
    breaksOnDamage = true,
    charges = { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = 40 } } },
    onComplete = { { block = "mob.teleport", to = "base" } },
  },
}
