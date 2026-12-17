-- Assist: last hits, denies and attack timing. You walk, it shoots.
--
-- Level "noMovement": this script cannot send a movement command, and the host passes on its attacks only at
-- targets that are in range, so it never makes your Operative walk. It decides one thing per window: is there
-- something worth my next attack right now?
--
--   1. A last hit: a Drone or camp member that my shot, ordered now, will kill (require("cyberlane.lasthit")
--      adds up everything else that is on its way to that unit first).
--   2. It holds fire if a last hit is coming up within one attack cooldown: any other attack now could miss it.
--   3. A deny: one of our own Drones that my shot will finish before the enemy can.
--   4. Otherwise, if `harass` is on, the enemy Operative in range that falls fastest.
--   5. Otherwise, if `push` is on, the lowest enemy Drone in range.
--
-- Parameters (all optional): deny (default true), harass (default true), push (default false).
--
-- An attack order replaces your move order: after a shot your Operative stands until you click again. The
-- one second of priority for a hand's movement or attack command applies; the script shoots when you have not
-- given an order for a second.
local cl = require("cyberlane")
local lasthit = require("cyberlane.lasthit")
local orbwalk = require("cyberlane.orbwalk")
local targeting = require("cyberlane.targeting")

local forecast, walker
local options = { deny = true, harass = true, push = false }
local HOLD = { hold = true }
local HOLD_DENY = { hold = true, deny = true }

function on_start(init)
  forecast = lasthit.new(init)
  walker = orbwalk.new(init)
  for key, value in pairs(init.params) do options[key] = value end
end

function on_window(view)
  forecast:update(view)
  local me = view.self
  if not me.alive then return end

  -- What my attack reaches from where I stand.
  local foes, own = {}, {}
  for _, e in ipairs(view.entities) do
    if (e.kind == "drone" or (e.kind == "neutral" and not e.inert)) and targeting.in_reach(me, e) then
      if e.team == view.team then own[#own + 1] = e else foes[#foes + 1] = e end
    end
  end

  local kill = forecast:pick(view, foes)
  if kill then
    walker:step(view, kill, HOLD)
    return
  end
  -- A last hit is coming up that I can only take if my attack is ready for it: nothing else gets this attack.
  if not forecast:can_spare(view, foes) then return end
  if options.deny then
    local deny = forecast:pick_deny(view, own)
    if deny then
      walker:step(view, deny, HOLD_DENY)
      return
    end
  end
  if options.harass then
    local foe = targeting.focus(view, cl.enemies("operative"), { extra = 0 })
    if foe then
      walker:step(view, foe, HOLD)
      return
    end
  end
  if options.push then
    local drone = targeting.lowest(foes)
    if drone then walker:step(view, drone, HOLD) end
  end
end
