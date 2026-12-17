-- Reading Program definitions: what a cast needs, how far it reaches, what shape it has, what it does.
-- Builds are public, so this works on your own Programs and on every other player's alike.
--
-- A definition is a tree of blocks, { id = "needle", root = { block = "act.active", ... } }. The functions here
-- only read; to change a definition, copy it (cyberlane.copy) and edit the copy.
--
-- local programs = require("cyberlane.programs")
local max = math.max

local P = {}

-- Slots of the vocabulary that hold child blocks.
local SLOTS = {
  "do", "onHit", "onEnd", "effects", "atPoint", "then", "else", "onStart", "onTick", "onComplete", "while",
  "standing", "onTrigger", "onAdd", "onThreshold", "onConsume", "stages",
}
local SINGLE = { "trigger", "recast", "hit", "charges", "cost", "upkeep" }

--- programs.amount(amount [, stats]) -> number
--- The value of an amount: a number, or a table with flat, weaponPower, compute, maxIntegrity, plating and
--- firewall parts that scale with `stats` (missing stats count as 0).
function P.amount(amount, stats)
  if type(amount) == "number" then return amount end
  if type(amount) ~= "table" then return 0 end
  stats = stats or {}
  return (amount.flat or 0)
    + (amount.weaponPower or 0) * (stats.weaponPower or 0)
    + (amount.compute or 0) * (stats.compute or 0)
    + (amount.maxIntegrity or 0) * (stats.maxIntegrity or 0)
    + (amount.plating or 0) * (stats.plating or 0)
    + (amount.firewall or 0) * (stats.firewall or 0)
end

local function visit(node, parent, slot, fn, depth)
  if type(node) ~= "table" or depth > 40 then return end
  if node.block then fn(node, parent, slot) end
  for i = 1, #SLOTS do
    local kids = node[SLOTS[i]]
    if type(kids) == "table" then
      if kids.block then
        visit(kids, node, SLOTS[i], fn, depth + 1)
      else
        for k = 1, #kids do visit(kids[k], node, SLOTS[i], fn, depth + 1) end
      end
    end
  end
  for i = 1, #SINGLE do
    local kid = node[SINGLE[i]]
    if type(kid) == "table" and kid.block then visit(kid, node, SINGLE[i], fn, depth + 1) end
  end
  if type(node.sources) == "table" then
    for k = 1, #node.sources do visit(node.sources[k], node, "sources", fn, depth + 1) end
  end
end

--- programs.walk(definition, fn)
--- Calls fn(node, parent, slot) for every block of a definition, parents before children.
function P.walk(definition, fn)
  visit(definition.root or definition, nil, nil, fn, 0)
end

--- programs.find(definition, block) -> node or nil
--- The first block with this id, for example programs.find(def, "del.line").
function P.find(definition, block)
  local found
  P.walk(definition, function(node)
    if not found and node.block == block then found = node end
  end)
  return found
end

--- programs.find_all(definition, block) -> list
--- Every block with this id.
function P.find_all(definition, block)
  local out = {}
  P.walk(definition, function(node)
    if node.block == block then out[#out + 1] = node end
  end)
  return out
end

--- programs.kind(definition) -> "active", "passive", "channel" or "toggle"
--- How the Program is activated.
function P.kind(definition)
  local block = definition.root and definition.root.block or ""
  return string.sub(block, 5)
end

--- programs.cast_time(definition) -> seconds
--- Wind-up between the command and the effect; for a channel, its length.
function P.cast_time(definition)
  local root = definition.root
  if root.block == "act.channel" then return root.seconds or 0 end
  return root.castTime or 0
end

--- programs.cost(definition) -> { bandwidth, energy, integrity }
--- Runtime cost of one use.
function P.cost(definition)
  local c = definition.root.cost or {}
  return { bandwidth = c.bandwidth or 0, energy = c.energy or 0, integrity = c.integrity or 0 }
end

--- programs.max_charges(definition) -> number
--- Charges the Program can hold; 0 for a passive without charges.
function P.max_charges(definition)
  local c = definition.root.charges
  return c and (c.max or 1) or 0
end

--- programs.recharge_seconds(definition) -> seconds or nil
--- Seconds per charge from its time source; nil if time does not recharge it.
function P.recharge_seconds(definition)
  local c = definition.root.charges
  if not c or not c.sources then return nil end
  for i = 1, #c.sources do
    if c.sources[i].block == "rch.time" then return c.sources[i].seconds end
  end
  return nil
end

local SHAPE = {
  ["del.line"] = "line", ["del.line_area"] = "line_area", ["del.cone"] = "cone", ["del.circle"] = "circle",
  ["del.nova"] = "nova", ["del.target_enemy"] = "enemy", ["del.target_ally"] = "ally", ["del.self"] = "self",
  ["del.attack"] = "attack", ["del.global"] = "global", ["del.split"] = "split", ["del.chain"] = "chain",
}

--- programs.deliveries(definition) -> list
--- What a cast sets off at once, in order: for every delivery or movement at cast level a table with shape
--- ("line", "line_area", "cone", "circle", "nova", "enemy", "ally", "self", "attack", "global", "dash", "blink",
--- "leap", "zone", "trap"), the block's node, the seconds of extra delay before it (del.delay, a circle's own
--- delay) and whether it touches enemies (hostile). Passives list what their trigger sets off.
function P.deliveries(definition)
  local out = {}
  local function add(list, delay)
    if type(list) ~= "table" then return end
    for i = 1, #list do
      local n = list[i]
      local b = n.block
      if b == "del.delay" then
        add(n["then"], delay + (n.seconds or 0))
      elseif b == "cnd.hp" or b == "cnd.time_in_state" then
        add(n["then"], delay)
        add(n["else"], delay)
      elseif SHAPE[b] then
        out[#out + 1] = { shape = SHAPE[b], node = n, delay = delay + (b == "del.circle" and (n.delay or 0) or 0), hostile = n.side ~= "ally" and b ~= "del.self" and b ~= "del.target_ally" }
      elseif b == "mob.dash" or b == "mob.blink" or b == "mob.leap" then
        out[#out + 1] = { shape = string.sub(b, 5), node = n, delay = delay, hostile = false }
      elseif b == "wld.zone" or b == "wld.trap" then
        out[#out + 1] = { shape = string.sub(b, 5), node = n, delay = delay, hostile = n.side ~= "ally" }
      end
    end
  end
  local root = definition.root
  add(root["do"], 0)
  add(root.onStart, 0)
  add(root.onTick, 0)
  add(root.onComplete, root.seconds or 0)
  add(root["while"], 0)
  add(root.standing, 0)
  if root.trigger then add(root.trigger.effects, 0) end
  return out
end

--- programs.aim(definition) -> "none", "point", "enemy" or "ally"
--- What a cast command has to name: nothing, a point, an enemy unit or an allied unit.
function P.aim(definition)
  local list = P.deliveries(definition)
  local aim = "none"
  for i = 1, #list do
    local shape, node = list[i].shape, list[i].node
    if shape == "enemy" then return "enemy" end
    if shape == "ally" then aim = "ally" end
    if aim == "none" then
      if shape == "line" or shape == "line_area" or shape == "cone" or shape == "circle" or shape == "blink" or shape == "leap" or shape == "trap" then
        aim = "point"
      elseif shape == "dash" and node.toward ~= "target" then
        aim = "point"
      end
    end
  end
  return aim
end

--- programs.range(definition) -> metres
--- How far from you a cast reaches: the range of its furthest delivery (plus the radius of a circle), the
--- radius of an area around you, or the distance of a movement.
function P.range(definition)
  local list = P.deliveries(definition)
  local best = 0
  for i = 1, #list do
    local shape, n = list[i].shape, list[i].node
    local r = 0
    if shape == "circle" then
      r = (n.range or 0) + (n.radius or 0)
    elseif shape == "nova" or shape == "zone" then
      r = n.radius or 0
    elseif shape == "dash" or shape == "blink" or shape == "leap" then
      r = n.distance or 0
    elseif shape == "trap" then
      r = n.range or 5
    else
      r = n.range or 0
    end
    best = max(best, r)
  end
  return best
end

--- programs.cast_range(definition) -> metres
--- The distance within which a cast can be aimed: the range of the first delivery that needs an aim (without a
--- circle's radius), or the radius of an area around you.
function P.cast_range(definition)
  local list = P.deliveries(definition)
  for i = 1, #list do
    local shape, n = list[i].shape, list[i].node
    if shape == "enemy" or shape == "ally" or shape == "line" or shape == "line_area" or shape == "cone" or shape == "circle" then return n.range or 0 end
    if shape == "nova" then return n.radius or 0 end
  end
  return P.range(definition)
end

local function mitigated(amount, kind, target)
  if not target or kind == "override" then return amount end
  local defence = kind == "kinetic" and (target.plating or 0) or (target.firewall or 0)
  return amount * 100 / (100 + max(0, defence))
end

-- Blocks that decide which units the effects below them land on.
local CARRIER = {
  ["del.line"] = true, ["del.line_area"] = true, ["del.cone"] = true, ["del.circle"] = true, ["del.nova"] = true,
  ["del.target_enemy"] = true, ["del.attack"] = true, ["del.global"] = true, ["del.split"] = true, ["del.chain"] = true,
  ["wld.zone"] = true, ["wld.trap"] = true,
}

--- programs.touches(node, class) -> boolean
--- True if a delivery block (a del.* block, a zone or a trap) touches units of `class`: "operative", "drone",
--- "neutral" or "structure". This is its `affects` list; a definition taken from a view has it filled in, and
--- for one written by hand the defaults of the vocabulary apply (everything but structures; del.global
--- Operatives only; del.attack everything).
function P.touches(node, class)
  local a = node.affects
  if type(a) ~= "table" then
    if node.block == "del.global" then return class == "operative" end
    if node.block == "del.attack" then return true end
    return class ~= "structure"
  end
  for i = 1, #a do
    if a[i] == class then return true end
  end
  return false
end

local function damage_of(n, stats, target)
  local a = P.amount(n.amount, stats)
  if target and n.pctOf and n.pctOf ~= "none" then
    local base = n.pctOf == "max" and target.maxIntegrity or n.pctOf == "current" and target.integrity or (target.maxIntegrity - target.integrity)
    a = a + (n.pct or 0) * (base or 0)
  end
  if n.block == "dmg.dot" then a = a * (n.seconds or 0) end
  return mitigated(a, n.type or "tech", target)
end

local function new_effect()
  return { damage = 0, stun = 0, root = 0, airborne = 0, slow = 0, slowSeconds = 0, knockback = 0, pull = 0, hold = 0, blocks = 0 }
end

-- Adds what the children of `node` do to one unit of `class` to `out`. A zone below is kept apart (out.zone).
local function collect(node, stats, target, class, out, depth)
  if depth > 40 then return end
  for s = 1, #SLOTS do
    local slot = SLOTS[s]
    local kids = node[slot]
    if type(kids) == "table" and slot ~= "else" then
      if kids.block then kids = { kids } end
      for i = 1, #kids do
        local n = kids[i]
        local b = n.block
        if b == "dmg.direct" or b == "dmg.dot" then
          out.damage = out.damage + damage_of(n, stats, target)
          out.blocks = out.blocks + 1
        elseif b == "dmg.execute" then
          out.blocks = out.blocks + 1
        elseif b == "cc.stun" then
          out.stun, out.blocks = max(out.stun, n.seconds or 0), out.blocks + 1
        elseif b == "cc.root" then
          out.root, out.blocks = max(out.root, n.seconds or 0), out.blocks + 1
        elseif b == "cc.airborne" then
          out.airborne, out.blocks = max(out.airborne, n.seconds or 0), out.blocks + 1
        elseif b == "cc.slow" then
          if (n.pct or 0) > out.slow then out.slow, out.slowSeconds = n.pct, n.seconds or 0 end
          out.blocks = out.blocks + 1
        elseif b == "cc.knockback" then
          out.knockback, out.blocks = max(out.knockback, n.distance or 0), out.blocks + 1
        elseif b == "cc.pull" then
          out.pull, out.blocks = max(out.pull, n.distance or 0), out.blocks + 1
        elseif b == "cc.silence" or b == "st.debuff" or b == "st.vulnerable" or b == "vis.reveal" or b == "stk.stack" then
          out.blocks = out.blocks + 1
        elseif b == "del.self" or b == "del.target_ally" or n.side == "ally" then
          -- nothing an enemy takes
        elseif b == "wld.zone" then
          if not class or P.touches(n, class) then
            local zone = new_effect()
            collect(n, stats, target, class, zone, depth + 1)
            zone.hold = max(zone.stun, zone.root, zone.airborne)
            zone.interval, zone.seconds = n.interval or 0.5, n.seconds or 3
            if not out.zone then out.zone = zone end
          end
        elseif CARRIER[b] then
          if not class or P.touches(n, class) then collect(n, stats, target, class, out, depth + 1) end
        elseif type(b) == "string" then
          collect(n, stats, target, class, out, depth + 1)
        end
      end
    end
  end
end

--- programs.effect(node [, stats [, target [, class]]]) -> table
--- What one unit takes from one hit of the delivery block `node` (from one pulse, if `node` is a zone): damage
--- (as programs.damage counts it), stun, root, airborne, slow with slowSeconds, knockback and pull, hold (the
--- longest of stun, root and airborne), and blocks, the number of hostile effects found (0: the hit does
--- nothing to such a unit). A zone that the hit leaves behind is not added in: it is `zone`, the same table
--- for one of its pulses, with its interval and seconds. With `class` only what lands on a unit of that class
--- counts: a delivery below that does not touch the class contributes nothing, and if `node` itself does not
--- touch it the result is empty.
function P.effect(node, stats, target, class)
  local out = new_effect()
  if class and CARRIER[node.block] and not P.touches(node, class) then return out end
  collect(node, stats, target, class, out, 0)
  out.hold = max(out.stun, out.root, out.airborne)
  if node.block == "wld.zone" then out.interval, out.seconds = node.interval or 0.5, node.seconds or 3 end
  return out
end

--- programs.damage(definition [, stats [, target [, class]]]) -> number
--- Direct damage one cast deals to one enemy it hits, as far as the definition tells: every dmg.direct below
--- the cast, with the owner's `stats` for scaling parts and, if `target` is given (integrity, maxIntegrity,
--- plating, firewall), its defences and the share-of-Integrity parts. Damage over time counts for its whole
--- duration. Conditions count their `then` branch; falloff, stacks and distance are left out. With `class`
--- ("operative", "drone", "neutral", "structure") only deliveries that touch that class count: a zone on
--- Drones only deals nothing to an Operative.
function P.damage(definition, stats, target, class)
  local total = 0
  local function add(list)
    if type(list) ~= "table" then return end
    for i = 1, #list do
      local n = list[i]
      local b = n.block
      if b == "dmg.direct" or b == "dmg.dot" then
        total = total + damage_of(n, stats, target)
      elseif b == "del.self" or b == "del.target_ally" or n.side == "ally" then
        -- nothing an enemy takes
      elseif class and CARRIER[b] and not P.touches(n, class) then
        -- nothing a unit of this class takes
      elseif b == "cnd.hp" or b == "cnd.time_in_state" then
        add(n["then"])
      elseif b == "wld.zone" then
        -- A zone pulses for as long as it lasts; a target that walks takes about half of the pulses.
        local before = total
        add(n.effects)
        local pulses = math.max(1, (n.seconds or 3) / (n.interval or 0.5))
        total = before + (total - before) * math.max(1, pulses / 2)
      else
        for s = 1, #SLOTS do
          local kids = n[SLOTS[s]]
          if type(kids) == "table" and SLOTS[s] ~= "else" then add(kids) end
        end
      end
    end
  end
  local root = definition.root
  add(root["do"])
  add(root.onStart)
  add(root.onComplete)
  if root.trigger then add(root.trigger.effects) end
  return total
end

--- programs.control(definition) -> table
--- The control a cast puts on an enemy it hits, as the longest of each kind: stun, root and airborne in
--- seconds, slow as a share with slowSeconds, knockback and pull in metres. hold is the longest time the
--- target cannot walk (stun, root or airborne).
function P.control(definition)
  local c = { stun = 0, root = 0, airborne = 0, slow = 0, slowSeconds = 0, knockback = 0, pull = 0, hold = 0 }
  P.walk(definition, function(n)
    local b = n.block
    if b == "cc.stun" then
      c.stun = max(c.stun, n.seconds or 0)
    elseif b == "cc.root" then
      c.root = max(c.root, n.seconds or 0)
    elseif b == "cc.airborne" then
      c.airborne = max(c.airborne, n.seconds or 0)
    elseif b == "cc.slow" then
      if (n.pct or 0) > c.slow then
        c.slow = n.pct
        c.slowSeconds = n.seconds or 0
      end
    elseif b == "cc.knockback" then
      c.knockback = max(c.knockback, n.distance or 0)
    elseif b == "cc.pull" then
      c.pull = max(c.pull, n.distance or 0)
    end
  end)
  c.hold = max(c.stun, c.root, c.airborne)
  return c
end

--- programs.stats(player, balance) -> table
--- The standing stats of a player as its public build gives them: all 17 body stats (`weaponPower`,
--- `attacksPerSecond`, `attackRange`, `projectileSpeed`, `maxIntegrity`, `regen`, `plating`, `firewall`,
--- `radius`, `resilience`, `moveSpeed`, `visionRange`, `compute`, `bandwidth`, `bandwidthRegen`, `energy`,
--- `energyRegen`). Temporary effects are not in a build and so not in here.
function P.stats(player, balance)
  local op = balance.operative
  local s = {
    weaponPower = op.attack.damage,
    attacksPerSecond = op.attack.attacksPerSecond,
    attackRange = op.attack.range,
    projectileSpeed = op.attack.projectileSpeed,
    maxIntegrity = op.integrity,
    regen = op.regenPerSecond,
    plating = op.plating,
    firewall = op.firewall,
    radius = op.radius,
    resilience = 0,
    moveSpeed = op.moveSpeed,
    visionRange = op.visionRange,
    compute = op.compute or 0,
    bandwidth = op.bandwidth,
    bandwidthRegen = op.bandwidthRegenPerSecond,
    energy = op.energy,
    energyRegen = op.energyRegenPerSecond,
  }
  local STAT = {
    attackDamage = "weaponPower",
    attacksPerSecond = "attacksPerSecond",
    attackRange = "attackRange",
    projectileSpeed = "projectileSpeed",
    integrity = "maxIntegrity",
    regen = "regen",
    plating = "plating",
    firewall = "firewall",
    radius = "radius",
    resilience = "resilience",
    moveSpeed = "moveSpeed",
    visionRange = "visionRange",
    compute = "compute",
    bandwidth = "bandwidth",
    bandwidthRegen = "bandwidthRegen",
    energy = "energy",
    energyRegen = "energyRegen",
  }
  for id, level in pairs(player.build.augments) do
    local a = balance.augments[id]
    if a and STAT[a.stat] then
      s[STAT[a.stat]] = s[STAT[a.stat]] + a.perLevel * level
      if a.integrityPerLevel then s.maxIntegrity = s.maxIntegrity + a.integrityPerLevel * level end
    end
  end
  return s
end

--- programs.describe(definition [, stats]) -> table
--- Everything above in one table: id, kind, aim, castTime, range, castRange, cost, maxCharges,
--- rechargeSeconds, damage, control, and deliveries.
function P.describe(definition, stats)
  return {
    id = definition.id,
    kind = P.kind(definition),
    aim = P.aim(definition),
    castTime = P.cast_time(definition),
    range = P.range(definition),
    castRange = P.cast_range(definition),
    cost = P.cost(definition),
    maxCharges = P.max_charges(definition),
    rechargeSeconds = P.recharge_seconds(definition),
    damage = P.damage(definition, stats),
    control = P.control(definition),
    deliveries = P.deliveries(definition),
  }
end

return P
