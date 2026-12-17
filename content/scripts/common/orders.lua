-- Purchase orders of the example bots, by team size and bot. WRITTEN BY THE LEAGUE: do not edit by hand.
--
-- `npm run orders` searches, for every bot, the order of purchases that wins most under the prices in
-- content/pricing.json, and writes content/scripts/orders.json and this file from it. A bot without an entry
-- for its team size plays the order written in its main.lua. A step names a Program of the bot's kit by id:
-- { program = id }, { augment = id }, or { replace = id, program = id, at = credits } (swap one Program for
-- another once build and purse together are worth `at` Credits).
return {
  ["1"] = {
    needle = {
      opening = {
        { program = "needle" },
        { program = "uplink" },
        { augment = "weapon" },
        { augment = "mobility" },
        { program = "lance" },
      },
      cycle = { "fireRate", "integrity", "plating", "plating", "weapon", "plating" },
    },
    lockdown = {
      opening = {
        { program = "spike" },
        { program = "uplink" },
        { augment = "compute" },
        { augment = "mobility" },
        { program = "lock" },
        { replace = "lock", program = "clamp", at = 9000 },
        { augment = "integrity" },
      },
      cycle = { "compute", "integrity", "compute", "weapon", "plating" },
    },
    stinger = {
      opening = {
        { program = "sting" },
        { program = "uplink" },
        { augment = "fireRate" },
        { augment = "compute" },
        { augment = "energy" },
        { augment = "integrity" },
        { augment = "weapon" },
        { program = "third" },
        { augment = "mobility" },
        { program = "quicken" },
      },
      cycle = { "fireRate", "plating", "weapon", "integrity", "integrity", "fireRate", "plating" },
    },
    bulwark = {
      opening = {
        { program = "bulwark" },
        { program = "uplink" },
        { augment = "plating" },
        { augment = "mobility" },
        { augment = "weapon" },
        { augment = "weapon" },
        { program = "patch" },
        { augment = "mobility" },
      },
      cycle = { "plating", "weapon", "weapon", "integrity" },
    },
    lunge = {
      opening = {
        { program = "lunge" },
        { program = "uplink" },
        { augment = "weapon" },
        { augment = "plating" },
        { program = "slip" },
        { augment = "plating" },
        { augment = "plating" },
        { program = "finish" },
      },
      cycle = { "weapon", "weapon", "fireRate", "integrity", "mobility", "weapon", "plating" },
    },
    mire = {
      opening = {
        { program = "pulse" },
        { program = "uplink" },
        { augment = "weapon" },
        { augment = "compute" },
        { augment = "firewall" },
        { program = "mire" },
        { augment = "energy" },
      },
      cycle = { "plating", "integrity", "compute", "weapon", "weapon", "compute", "plating" },
    },
    ghost = {
      opening = {
        { augment = "energy" },
        { augment = "mobility" },
        { augment = "weapon" },
        { augment = "weapon" },
        { augment = "mobility" },
      },
      cycle = { "integrity", "weapon", "plating", "weapon", "plating" },
    },
    baseline = {
      opening = {
        { augment = "weapon" },
        { augment = "mobility" },
        { augment = "mobility" },
      },
      cycle = { "integrity", "plating", "weapon", "plating", "weapon" },
    },
    snare = {
      opening = {
        { program = "spear" },
        { program = "uplink" },
        { augment = "mobility" },
        { program = "snare" },
      },
      cycle = { "plating", "weapon", "integrity", "weapon", "plating", "bandwidth" },
    },
    ram = {
      opening = {
        { program = "ram" },
        { program = "uplink" },
        { augment = "mobility" },
        { augment = "integrity" },
        { program = "aegis" },
        { augment = "integrity" },
        { augment = "plating" },
        { program = "stride" },
        { augment = "mobility" },
      },
      cycle = { "plating", "weapon", "integrity", "weapon", "plating", "weapon", "weapon" },
    },
    carry = {
      opening = {  },
      cycle = { "weapon", "fireRate", "weapon", "fireRate", "weapon", "critChance" },
    },
  },
  ["4"] = {
    needle = {
      opening = {
        { program = "needle" },
        { program = "uplink" },
        { augment = "firewall" },
        { augment = "mobility" },
        { program = "lance" },
        { augment = "integrity" },
        { augment = "weapon" },
      },
      cycle = { "bandwidth", "weapon", "compute", "plating", "integrity", "integrity", "compute" },
    },
    lockdown = {
      opening = {
        { program = "spike" },
        { program = "uplink" },
        { program = "lock" },
        { augment = "compute" },
        { augment = "integrity" },
        { augment = "plating" },
        { replace = "lock", program = "clamp", at = 12000 },
        { augment = "compute" },
      },
      cycle = { "compute", "integrity", "compute", "weapon", "plating", "bandwidth" },
    },
    stinger = {
      opening = {
        { program = "sting" },
        { program = "uplink" },
        { augment = "fireRate" },
        { program = "quicken" },
        { augment = "fireRate" },
        { augment = "integrity" },
        { program = "third" },
      },
      cycle = { "fireRate", "weapon", "integrity", "fireRate", "plating", "mobility", "plating" },
    },
    bulwark = {
      opening = {
        { program = "bulwark" },
        { program = "uplink" },
        { program = "patch" },
        { augment = "mobility" },
      },
      cycle = { "plating", "weapon", "integrity", "firewall", "weapon" },
    },
    lunge = {
      opening = {
        { program = "lunge" },
        { program = "uplink" },
        { augment = "mobility" },
        { program = "finish" },
        { program = "slip" },
      },
      cycle = { "mobility", "mobility", "integrity", "weapon", "weapon", "fireRate" },
    },
    mire = {
      opening = {
        { program = "pulse" },
        { program = "uplink" },
        { augment = "bandwidth" },
        { augment = "integrity" },
        { program = "mire" },
        { augment = "compute" },
      },
      cycle = { "fireRate", "compute", "weapon", "compute", "integrity", "plating", "integrity" },
    },
    ghost = {
      opening = {
        { augment = "weapon" },
        { augment = "mobility" },
      },
      cycle = { "weapon", "integrity", "mobility", "mobility", "weapon", "integrity", "plating" },
    },
    baseline = {
      opening = {
        { augment = "mobility" },
        { augment = "bandwidth" },
      },
      cycle = { "fireRate", "integrity", "weapon", "weapon", "integrity", "plating" },
    },
    snare = {
      opening = {
        { program = "spear" },
        { program = "uplink" },
        { program = "snare" },
        { augment = "integrity" },
        { augment = "compute" },
        { augment = "integrity" },
      },
      cycle = { "compute", "bandwidth", "compute", "plating", "weapon" },
    },
    ram = {
      opening = {
        { program = "ram" },
        { program = "uplink" },
        { augment = "mobility" },
        { augment = "mobility" },
        { augment = "integrity" },
        { augment = "mobility" },
        { program = "aegis" },
        { program = "stride" },
        { augment = "fireRate" },
        { augment = "integrity" },
      },
      cycle = { "plating", "fireRate", "integrity", "weapon", "weapon", "compute", "compute" },
    },
  },
}
