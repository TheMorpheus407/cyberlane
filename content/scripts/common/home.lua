-- Leaving the field and coming back: low Integrity, a shopping trip, the Uplink, the purchases, the healing.
--
-- The bot is in one of two modes. In the field it plays; at "home" it is on its way to the base or standing in
-- it. It goes home when it is low and somebody is around to finish it off, or when it carries enough Credits
-- that the next purchases are worth the walk. It comes back when the shopping is done and it is healed.
local retreat = require("cyberlane.retreat")
local geo = require("cyberlane.geometry")
local tactics = require("common.tactics")

local home = {}

-- Fraction of Integrity below which the bot goes home no matter what.
local LAST_RESERVE = 0.15

local function enemy_operative_within(bot, range)
  local me = bot.me
  for _, e in ipairs(bot.scene.enemy_ops) do
    if geo.dist(e.x, e.y, me.x, me.y) <= range then return true end
  end
  return false
end

--- home.step(bot, view) -> boolean
--- Handles retreat and shopping trips. True if it gave this window's orders; false if the bot is in the field
--- and free to play.
function home.step(bot, view)
  local me, style, planner = bot.me, bot.style, bot.planner
  if bot.mode == "field" then
    local low = retreat.should(view, { below = style.retreat_at, reserve = LAST_RESERVE, near = 16 })
    local shopping = planner:wants_trip(view, style.shop_at, style.shop_factor) and not enemy_operative_within(bot, 12)
    if low or shopping then bot.mode = "home" end
  end
  if bot.mode ~= "home" then
    -- Passing through the base anyway: buy.
    if me.canShop then planner:buy(view) end
    return false
  end
  -- Running away with an enemy near: the bot's escape Program, if it has one.
  if not me.inBase and not bot.cast_sent and view.tick - bot.cast_tick >= 2 * bot.init.windowTicks then
    -- A bot may bring its own way out (spec.escape); the default is its kit: the escape Program, and whatever
    -- else of it lands for certain on whoever is chasing.
    local escape = bot.spec.escape
    local cast
    if escape then cast = escape(bot, view) else cast = tactics.retreat(bot, view, bot.spec.retreat_kit or bot.spec.kit or {}) end
    if cast then
      bot.cast_tick = view.tick
      return true
    end
  end
  local state = retreat.go_home(view, bot.tracker)
  bot.doing = "home: " .. state
  if state ~= "home" then return true end
  -- In the base: buy what the Credits pay for, then wait until healed.
  if planner:buy(view) then return true end
  if me.integrity >= me.maxIntegrity * style.return_at then
    bot.mode = "field"
    return false
  end
  bot.doing = "home: healing"
  return true
end

return home
