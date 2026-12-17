-- Assist: dodging.
--
-- You play; this script only takes your feet for the moment it needs to step out of something. It asks for
-- the level "full" because stepping aside is a movement command. Switch it off for a moment with the movement
-- switch, or pause every script with the pause key.
--
-- What it leaves, and what it cannot leave, is explained in require("cyberlane.dodge"). In short: it dodges
-- what the view shows coming and what geometry lets it leave in time, and it takes a hit that costs less than
-- `min_value` points instead of walking away from what you were doing.
--
-- Parameters (all optional): min_value (default 20), channel_value (points a hit must cost before an Uplink or
-- another channel is given up for it; default a quarter of your Integrity).
--
-- A hand's movement command has priority for one second. While you are steering, the script cannot dodge for
-- you; it tells you so once in the log.
local cl = require("cyberlane")
local dodge = require("cyberlane.dodge")

local dodger
local told = false

function on_start(init)
  dodger = dodge.new(init, init.params)
end

function on_window(view)
  local x, y, threat = dodger:react(view)
  if not x then return end
  local ok, reason = cl.move(x, y)
  if not ok and reason == "hand" and not told then
    told = true
    cl.log("assist-dodge: something is coming, but your own movement has priority for a second")
  end
end
