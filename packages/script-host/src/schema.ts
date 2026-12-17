// The shape of everything a script reads: the view of a window and the events in it, field by field.
//
// This table is the single description of the read side of the scripting API. Three things are made from it:
// the encoder that packs a view for the Lua state, the Lua source of the decoders that unpack it into tables,
// and the reference in docs/scripting/api.md. Field names are those of the rules core's view (packages/sim,
// view/view.ts), unchanged, so a script, the browser client and the protocol speak about the same things.
//
// A field the rules core adds later is not lost silently: test/schema.test.ts walks real views and fails on any
// field this table does not know. Adding it is one line here; nothing else changes, and scripts that do not
// read the new field keep working. Events of a type this table does not know are passed through as plain
// tables without a line here.
import type { Interner, Writer } from "./codec.ts";
import { writeAny } from "./codec.ts";

/**
 * How a field travels and what a script finds in the table.
 * int, num, str, bool: always there. The "o" variants may be nil. struct, list: nested tables.
 * nums: a list of numbers. any: plain data of any shape. events: a list of event tables.
 * skip: known to the host, not part of the packed table (builds are sent separately, and only when they change).
 */
export type FieldKind = "int" | "oint" | "num" | "onum" | "str" | "ostr" | "bool" | "obool" | "struct" | "ostruct" | "list" | "olist" | "nums" | "any" | "events" | "skip";

export interface Field {
  name: string;
  kind: FieldKind;
  /** struct, ostruct, list, olist: the shape of the nested table(s). */
  of?: Struct;
  doc: string;
}

export interface Struct {
  name: string;
  doc: string;
  fields: Field[];
}

type Row = [name: string, kind: FieldKind, doc: string] | [name: string, kind: FieldKind, of: Struct, doc: string];

function struct(name: string, doc: string, rows: Row[]): Struct {
  return {
    name,
    doc,
    fields: rows.map((r) => (r.length === 4 ? { name: r[0], kind: r[1], of: r[2], doc: r[3] } : { name: r[0], kind: r[1], doc: r[2] })),
  };
}

// ---- shared parts -----------------------------------------------------------------------------------------------

export const EFFECT = struct("Effect", "A status on a unit you can see.", [
  ["kind", "str", "slow, haste, stun, root, airborne, buff, debuff, shield, dot, hot, stack, reveal or empower."],
  ["name", "str", 'buff, debuff: the stat. stack: the stack\'s name, if its owner is yours or in sight. Otherwise "".'],
  ["value", "num", "Slow or haste share, stat amount, shield left, stack count, attacks left."],
  ["ticksLeft", "oint", "Ticks until it ends; nil for a status without an end."],
  ["hostile", "bool", "Put there by the other team than the unit's own."],
]);

export const CASTING = struct("Casting", "A wind-up or channel in progress.", [
  ["program", "str", "Program id from the caster's public build."],
  ["kind", "str", '"windup" or "channel".'],
  ["ticksLeft", "int", "Ticks until it ends."],
  ["x", "onum", "Aim point of an aimed cast; nil for casts on units and unaimed ones."],
  ["y", "onum", "See x."],
]);

export const PROGRAM_STATE = struct("ProgramState", "Run-time state of one Program of yours or of an ally.", [
  ["id", "str", "Program id."],
  ["charges", "int", "Charges held."],
  ["maxCharges", "int", "Largest number of charges."],
  ["fill", "num", "Progress toward the next charge, 0 to 1."],
  ["stage", "int", "Recast: number of the stage that can be cast next; 0 if none is pending."],
  ["stageTicksLeft", "int", "Recast: ticks left to cast that stage."],
  ["on", "bool", "Toggle: currently on."],
  ["borrowed", "any", "Your temporary copied Program definition, or nil."],
  ["sellLockedUntil", "oint", "Tick when you can sell this Program, or nil for allies."],
]);

export const POINT = struct("Point", "A place on the map, in metres.", [
  ["x", "num", "Metres from the left edge."],
  ["y", "num", "Metres from the top edge."],
]);

export const BUFF = struct("Buff", "A camp buff on an Operative you see, or the buff a pickup holds.", [
  ["name", "str", '"ESCORT", "BITE" or "OVERCLOCK".'],
  ["ticksLeft", "int", "Operative: ticks until the buff ends. Pickup: ticks the buff would last on whoever collects it now."],
]);

export const OBJECTIVE = struct("Objective", "The Relay or the Wrecker. Both are listed for both teams; what the game announces is always known, a capture in progress only while you see the Relay.", [
  ["id", "str", 'Id on the map: "relay" or "wrecker".'],
  ["type", "str", '"relay" or "wrecker".'],
  ["x", "num", "Position in metres (the Wrecker: its pit)."],
  ["y", "num", "Position in metres."],
  ["radius", "num", "Body radius in metres."],
  ["entityId", "int", "Handle of its entity. The Wrecker is attacked under this handle while you see it."],
  ["visible", "bool", "Your team sees it right now."],
  ["up", "bool", "Public. Relay: it can be captured (the match is past its start time). Wrecker: it stands in its pit."],
  ["owner", "ostr", 'Public. Relay: the team that holds it. Wrecker: the team that took it last. nil: nobody.'],
  ["lockedUntilTick", "oint", "Public, Relay: tick until which it cannot be captured; nil when it can."],
  ["captureRadius", "num", "Relay: metres around it within which an Operative counts for a capture; 0 for the Wrecker."],
  ["capturingTeam", "ostr", "Relay, only while visible: the team whose capture is in progress."],
  ["captureProgress", "onum", "Relay, only while visible: progress of that capture, 0 to 1."],
  ["respawnTick", "oint", "Public, Wrecker: tick at which it stands in its pit again; nil while it is up."],
  ["lane", "ostr", "Public, Wrecker: the lane the mech of the last take was sent to."],
]);

// ---- the view ---------------------------------------------------------------------------------------------------

export const ENTITY = struct("Entity", "A unit, shot or pickup your team sees right now. Structures and zones have their own lists.", [
  ["id", "int", "Handle: your team's number for this thing. Commands name targets by handle."],
  ["kind", "str", '"operative", "drone", "neutral", "projectile", "pickup" or "sensor" (a Sensor of the ESCORT buff).'],
  ["subtype", "str", 'Drones: "melee", "ranged", "siege" or "wrecker" (the mech of a taken Wrecker). Neutrals: the camp type, "relay" or "wrecker". Shots: "attack", "program" or "homing". Pickups: the buff.'],
  ["team", "str", '"A", "B" or "N" (neutral).'],
  ["x", "num", "Position in metres."],
  ["y", "num", "Position in metres."],
  ["radius", "num", "Body radius in metres."],
  ["integrity", "num", "Current Integrity."],
  ["maxIntegrity", "num", "Maximum Integrity."],
  ["seat", "int", "Seat of the player for Operatives, otherwise -1."],
  ["lane", "ostr", "Lane id for Drones, otherwise nil."],
  ["targetId", "oint", "What the unit is attacking, if you see that target. Always nil for enemy Operatives."],
  ["sourceId", "oint", "Shots: who fired it, if you see the attacker. Sensors: the Operative they circle, if you see it."],
  ["inert", "bool", "Cannot be attacked: the Relay (it is held by standing at it)."],
  ["shield", "num", "Sum of the unit's shields."],
  ["moveSpeed", "num", "Current movement speed in metres per second; 0 for things that do not walk."],
  ["effects", "list", EFFECT, "Statuses on the unit."],
  ["disabled", "bool", "Cannot act: stunned, knocked up or being pushed."],
  ["rooted", "bool", "Cannot walk."],
  ["casting", "ostruct", CASTING, "Operatives: wind-up or channel in progress."],
  ["vx", "num", "Shots of Programs: velocity in metres per second; otherwise 0."],
  ["vy", "num", "See vx."],
  ["rangeLeft", "num", "Shots of Programs: metres left to fly; otherwise 0."],
  ["program", "ostr", "Shots: id of the Program behind it, if you see its owner."],
  ["vision", "num", "Your team's units: radius within which this unit sees for the team; otherwise 0."],
  ["hidden", "bool", "Your team's Operatives: no enemy sees it while it is in cover, smoke or stealth; otherwise false."],
  ["buffs", "list", BUFF, "Operatives: the camp buffs it holds. Pickups: the one buff it holds. Otherwise empty."],
  ["expiresIn", "int", "Pickups: ticks until it disappears; otherwise 0."],
  ["detects", "bool", "Your team's Sensors: also sees into cover and reveals hidden traps in its whole radius."],
  ["attackCharge", "num", "Operatives: normalized weapon-charge progress (0 to 1) for charged attack passives and empowered attacks; 0 otherwise."],
]);

export const ZONE = struct("Zone", "An area on the ground your team sees: a zone, an announced hit (telegraph), a trap, or a field object such as a wall segment, a barrier or a portal pad.", [
  ["id", "int", "Handle."],
  ["kind", "str", '"zone", "telegraph" (a delayed hit that has not landed yet), "trap", "barrier", "portal", "wall", "pickup", "smoke", "brush" or "time_stop".'],
  ["team", "str", '"A", "B" or "N".'],
  ["x", "num", "Centre in metres."],
  ["y", "num", "Centre in metres."],
  ["radius", "num", "Radius in metres."],
  ["ticksLeft", "oint", "Ticks until it ends (telegraph: until it hits); nil for an aura without an end."],
  ["follows", "bool", "Follows its owner (an aura)."],
  ["stopsMove", "str", 'Whose walking, dashes and pushes it stops: "none", "all", or "enemy" (every team but `team`). Walls and Enclosures.'],
  ["stopsShots", "str", 'Whose projectiles it stops: "none", "all", or "enemy" (every team but `team`). Walls, Enclosures and projectile barriers.'],
  ["sourceId", "oint", "Handle of the owner, if you see the owner."],
  ["program", "ostr", "Id of the Program behind it, if you see its owner."],
]);

export const STRUCTURE = struct("Structure", "A Node, Gate or Core. All structures of the map are listed; their public state is always known.", [
  ["id", "int", "Handle."],
  ["mapId", "str", 'Id on the map, for example "B.top.gate".'],
  ["team", "str", '"A" or "B".'],
  ["kind", "str", '"outer", "middle", "gate" or "core".'],
  ["lane", "ostr", "Lane id, nil for the Core."],
  ["x", "num", "Position in metres."],
  ["y", "num", "Position in metres."],
  ["radius", "num", "Body radius in metres."],
  ["attackRange", "num", "Range of its attack in metres."],
  ["status", "str", 'Public: "up", "down" (a Gate that will recharge) or "destroyed".'],
  ["vulnerable", "bool", "Public: can be damaged right now."],
  ["backOnlineTick", "oint", "Public: tick at which a downed Gate comes back."],
  ["visible", "bool", "Your team sees it right now. Integrity and target are known only then."],
  ["integrity", "onum", "Current Integrity while visible, else nil."],
  ["maxIntegrity", "num", "Maximum Integrity."],
  ["targetId", "oint", "What it is shooting at, if you see both."],
  ["vision", "num", "Your team's standing structures: vision radius; otherwise 0."],
]);

export const PLAYER = struct("Player", "One entry per seat. Kills, deaths, assists and builds are public; the rest is known for allies only.", [
  ["seat", "int", "Seat number."],
  ["team", "str", '"A" or "B".'],
  ["entityId", "int", "Handle of the player's Operative."],
  ["kills", "int", "Kills."],
  ["deaths", "int", "Deaths."],
  ["assists", "int", "Assists."],
  ["build", "skip", "Public: { augments = { id = level }, programs = { definitions } }. Read-only; copy it before changing it."],
  ["credits", "onum", "Allies only."],
  ["lastHits", "oint", "Allies only."],
  ["alive", "obool", "Allies only."],
  ["respawnTick", "oint", "Allies only: tick of the respawn while dead."],
  ["buildPrice", "num", "Public: P(E) of the equipped build in Credits."],
  ["programs", "olist", PROGRAM_STATE, "Allies only: charges and recast state per Program."],
]);

export const SELF = struct("Self", "Your own Operative in full.", [
  ["id", "int", "Handle of your Operative."],
  ["seat", "int", "Your seat."],
  ["team", "str", '"A" or "B".'],
  ["x", "num", "Position in metres."],
  ["y", "num", "Position in metres."],
  ["radius", "num", "Body radius in metres."],
  ["alive", "bool", "False while you wait for the respawn."],
  ["integrity", "num", "Current Integrity."],
  ["maxIntegrity", "num", "Maximum Integrity."],
  ["credits", "num", "Credits you hold."],
  ["build", "skip", "Your build: { augments, programs }. Read-only; cyberlane.build() gives a copy to change."],
  ["attackDamage", "num", "Damage of a basic attack before the target's Plating."],
  ["attackRange", "num", "Metres from your centre to the target's edge."],
  ["attackCooldown", "num", "Ticks between two attacks."],
  ["attackReadyIn", "num", "Ticks until the next attack is ready; 0 = ready."],
  ["moveSpeed", "num", "Metres per second."],
  ["visionRange", "num", "Metres."],
  ["plating", "num", "Defence against Kinetic damage."],
  ["firewall", "num", "Defence against Tech damage."],
  ["inBase", "bool", "Standing in your base."],
  ["inCover", "bool", "Standing in a cover patch."],
  ["hidden", "bool", "No enemy sees you while you are in cover, smoke or stealth (an attack or cast from cover shows you for 2 s)."],
  ["canShop", "bool", "A purchase would be accepted now (in your base, or dead)."],
  ["respawnIn", "num", "Ticks until the respawn; 0 while alive."],
  ["order", "str", 'Standing order: "none", "move" or "attack". With "none" your Operative stands guard: it attacks enemies in attack range and answers whoever damages it, at most balance.operative.guard.leash metres from its place, and an "attack" you did not order is that. After `stop` it holds until its next move, attack or attack-move.'],
  ["targetId", "oint", "Handle of the unit you are ordered to attack, if you see it."],
  ["moving", "bool", "Walking along a route."],
  ["bandwidth", "num", "Current Bandwidth."],
  ["maxBandwidth", "num", "Maximum Bandwidth."],
  ["energy", "num", "Current Energy."],
  ["maxEnergy", "num", "Maximum Energy."],
  ["compute", "num", "Compute, the scaling stat of Programs."],
  ["shield", "num", "Sum of your shields."],
  ["effects", "list", EFFECT, "Statuses on you."],
  ["disabled", "bool", "Cannot act: stunned, knocked up or being pushed."],
  ["rooted", "bool", "Cannot walk."],
  ["casting", "ostruct", CASTING, "Your wind-up or channel in progress."],
  ["programs", "list", PROGRAM_STATE, "Charges and recast state of your Programs."],
  ["revision", "int", "Build revision; a purchase can be bound to it."],
  ["buildPrice", "num", "P(E) of your equipped build in Credits."],
  ["route", "nums", "Your remaining route as x, y, x, y, ..., next waypoint first; empty while standing."],
  ["attackMove", "ostruct", POINT, "The point an attack-move walks to while one is in progress."],
  ["buffs", "list", BUFF, "The camp buffs you hold."],
  ["regen", "num", "Integrity regenerated per second."],
  ["bandwidthRegen", "num", "Bandwidth regenerated per second."],
  ["energyRegen", "num", "Energy regenerated per second."],
  ["projectileSpeed", "num", "Basic-attack projectile speed in metres per second."],
  ["resilience", "num", "Control resilience in percentage points (0 to 50)."],
  ["critChance", "num", "Basic-attack critical strike chance in percentage points (0 to 100)."],
  ["lifesteal", "num", "Body-stat lifesteal in percentage points (0 to 30)."],
  ["kineticPen", "num", "Plating penetration for Kinetic damage in percentage points (0 to 45)."],
  ["techPen", "num", "Firewall penetration for Tech damage in percentage points (0 to 45)."],
  ["healPower", "num", "Heal and shield power amplification in percentage points (0 to 60)."],
  ["rechargeHaste", "num", "Program recharge speed haste in percentage points (0 to 60)."],
]);

// ---- events -----------------------------------------------------------------------------------------------------

function event(type: string, doc: string, rows: Row[]): Struct {
  return struct(type, doc, [["tick", "int", "Tick at which it happened."], ...rows]);
}

/**
 * Events by their `type`. Every event table also carries `type`. The last four are made by the host from what
 * the view shows or from its own state; they are marked, and the first of them goes away when the rules core
 * sends status events itself.
 */
export const EVENTS: Struct[] = [
  event("damage", "A unit you see took damage.", [
    ["target", "int", "Handle of the unit hit."],
    ["attacker", "oint", "Handle of the attacker, if you see it."],
    ["amount", "num", "Integrity lost."],
    ["damageType", "str", '"kinetic", "tech" or "override".'],
    ["sourceKind", "str", "What dealt it: basicAttack, program, drone, structure, neutral."],
    ["program", "ostr", "Id of the Program that dealt it; only together with the attacker."],
    ["absorbed", "onum", "Part of the damage a shield took."],
    ["critical", "obool", "True for a critical basic attack when you see the attacker."],
  ]),
  event("attack", "A unit you see launched a basic attack.", [
    ["attacker", "int", "Handle of the attacker."],
    ["target", "oint", "Handle of the target, if you see it."],
    ["extraTargets", "any", "Optional list of handles of visible secondary targets struck by a split volley on this attack."],
  ]),
  event("attackArc", "A chaining arc (`del.chain`) jumped across one or more units you see.", [
    ["attacker", "oint", "Handle of the attacker, if you see it."],
    ["targets", "nums", "Ordered handles of the visible units hit by the chain."],
    ["program", "ostr", "Id of the Program behind the chain; only together with the attacker."],
  ]),
  event("death", "A unit you see died.", [["entity", "int", "Handle."]]),
  event("respawn", "An Operative you see respawned.", [["entity", "int", "Handle."]]),
  event("kill", "Public kill feed: an Operative was killed.", [
    ["victimSeat", "int", "Seat of the victim."],
    ["killerSeat", "int", "Seat of the killer, -1 if nobody is credited."],
    ["assistSeats", "nums", "Seats that assisted."],
  ]),
  event("structure", "Public: a structure changed.", [
    ["structure", "int", "Handle of the structure."],
    ["change", "str", '"destroyed", "down" or "restored".'],
  ]),
  event("wave", "Public: a Drone wave was created.", [["wave", "int", "Wave counter."]]),
  event("pickup", "A unit you see collected a pickup.", [
    ["entity", "int", "Handle of the unit."],
    ["buff", "str", "Name of the buff."],
    ["implemented", "bool", "False for a buff that is switched off in the data."],
    ["ticks", "oint", "Ticks the buff will last on that unit."],
  ]),
  event("objective", "Public: the Relay changed hands, or the Wrecker returned to its pit or was taken.", [
    ["objective", "str", '"relay" or "wrecker".'],
    ["change", "str", '"captured" (Relay), "spawned" or "taken" (Wrecker).'],
    ["team", "ostr", "The team that captured or took it; nil for spawned."],
    ["lane", "ostr", "taken: the lane the mech will join."],
  ]),
  event("credits", "Private: you received Credits.", [
    ["amount", "num", "Credits."],
    ["reason", "str", "Why."],
  ]),
  event("lastHit", "Private: you dealt the killing blow on a Drone or neutral.", [
    ["target", "oint", "Handle of the unit, if your team saw it die."],
    ["kind", "str", '"drone" or "neutral".'],
    ["subtype", "str", "Drone or camp type."],
    ["denied", "bool", "It was your own Drone (a deny pays you nothing)."],
    ["credits", "num", "What the blow paid you."],
  ]),
  event("purchase", "Private: a purchase of yours went through.", [
    ["cost", "num", "Credits spent."],
    ["refund", "onum", "Credits refunded when the new build is cheaper."],
    ["credits", "num", "Credits left."],
    ["price", "onum", "P(E) of the new build."],
    ["revision", "oint", "New build revision."],
  ]),
  event("rejected", "Private: the rules core refused a command of yours.", [
    ["seq", "int", "Sequence number of the command."],
    ["command", "str", "Command type."],
    ["reason", "str", "Why, for example outOfRange, noCharge, notVisible, cannotShopHere."],
    ["errors", "any", "invalidProgram: the validation messages."],
  ]),
  event("matchEnd", "Public: the match is over.", [["winner", "str", '"A", "B" or "draw".']]),
  event("cast", "An Operative you see cast a Program.", [
    ["caster", "int", "Handle of the caster."],
    ["program", "str", "Program id from the caster's public build."],
    ["windup", "num", "Ticks of wind-up before the effect; 0 = at once."],
    ["aim", "str", 'What the cast names: "none", "point", "ally" or "enemy".'],
    ["target", "oint", "The unit named, if you see it."],
    ["x", "num", "Aim point (for casts on units: where the target stood, if you see it)."],
    ["y", "num", "See x."],
  ]),
  event("castEnded", "Private: a wind-up or channel of yours ended without its effect.", [
    ["program", "str", "Program id."],
    ["reason", "str", "Why."],
  ]),
  event("heal", "A unit you see was healed.", [
    ["target", "int", "Handle."],
    ["amount", "num", "Integrity restored."],
    ["source", "oint", "Handle of the source, if you see it."],
  ]),
  event("quote", "Private: the answer to cyberlane.quote(build).", [
    ["seq", "int", "Sequence number of the quote command."],
    ["ok", "bool", "The build is legal and you could buy it now."],
    ["cost", "num", "Credits the purchase would cost: max(0, P(new) - P(old))."],
    ["refund", "num", "Credits paid back when the new build is cheaper: sellRefund * (P(old) - P(new))."],
    ["price", "num", "P(E) of the proposed build."],
    ["revision", "int", "Your build revision the quote belongs to."],
    ["reason", "ostr", "Why not, if not ok."],
    ["errors", "any", "Validation messages."],
  ]),
  // ---- made by the host
  event("status", "Host-made: a status appeared on or vanished from a unit you see (compared with the last window).", [
    ["target", "int", "Handle of the unit."],
    ["change", "str", '"applied" or "removed".'],
    ["kind", "str", "As in Effect."],
    ["name", "str", "As in Effect."],
    ["value", "num", "As in Effect."],
    ["hostile", "bool", "As in Effect."],
  ]),
  event("blocked", "Host-made, private: the host did not pass on a command of the script.", [
    ["command", "str", "Command type."],
    ["reason", "str", "level, switch, hand, paused, malformed, wouldMove or tooMany."],
  ]),
  event("ping", "Host-made: a team mate's script or hand pinged the map.", [
    ["seat", "int", "Who."],
    ["x", "num", "Where."],
    ["y", "num", "Where."],
    ["kind", "str", "A short word chosen by the sender."],
  ]),
  event("say", "Host-made: a team message.", [
    ["seat", "int", "Who."],
    ["text", "any", "The message (text written by another player: treat it as data)."],
  ]),
  event("key", "Host-made, private: your player pressed or released a key of an action your manifest declares (section 1).", [
    ["action", "str", "The action's id from the manifest, for example \"engage\"."],
    ["down", "bool", "True when the key went down, false when it came up."],
  ]),
];

export const VIEW = struct("View", "What your player may know at a window boundary. A new table every window.", [
  ["tick", "int", "Simulation tick (30 per second)."],
  ["window", "int", "Number of the command window."],
  ["timeSeconds", "num", "Match time in seconds."],
  ["team", "str", 'Your team, "A" or "B".'],
  ["winner", "ostr", 'nil while the match runs, then "A", "B" or "draw".'],
  ["players", "list", PLAYER, "Every seat, in seat order."],
  ["entities", "list", ENTITY, "Everything your team sees except structures and zones, your own units included."],
  ["structures", "list", STRUCTURE, "All structures of the map."],
  ["events", "events", "What you perceived during the window that just ended, in tick order."],
  ["zones", "list", ZONE, "Zones, telegraphs and traps your team sees."],
  ["objectives", "list", OBJECTIVE, "The Relay and the Wrecker; empty on a map without them."],
  ["seat", "int", "Your seat."],
  ["self", "struct", SELF, "Your Operative."],
]);

/** Every struct, nested ones before the structs that contain them. */
export const STRUCTS: Struct[] = [EFFECT, CASTING, PROGRAM_STATE, POINT, BUFF, OBJECTIVE, ENTITY, ZONE, STRUCTURE, PLAYER, SELF, ...EVENTS, VIEW];

// ---- encoder ----------------------------------------------------------------------------------------------------

const NIL_INT = -2147483648;

/** Numeric codes of the field kinds; everything from Struct on has a nested part after the packed one. */
const Code = { Int: 0, OInt: 1, Num: 2, ONum: 3, Str: 4, OStr: 5, Bool: 6, OBool: 7, Struct: 8, OStruct: 9, List: 10, OList: 11, Nums: 12, Any: 13, Events: 14 } as const;
type Code = (typeof Code)[keyof typeof Code];

const CODE: Record<Exclude<FieldKind, "skip">, Code> = {
  int: Code.Int,
  oint: Code.OInt,
  num: Code.Num,
  onum: Code.ONum,
  str: Code.Str,
  ostr: Code.OStr,
  bool: Code.Bool,
  obool: Code.OBool,
  struct: Code.Struct,
  ostruct: Code.OStruct,
  list: Code.List,
  olist: Code.OList,
  nums: Code.Nums,
  any: Code.Any,
  events: Code.Events,
};

interface Plan {
  struct: Struct;
  names: string[];
  codes: Code[];
  of: (Plan | null)[];
  /** Bytes of the packed part: one number or marker per field. */
  packed: number;
  /** string.unpack format of the packed part. */
  format: string;
}

const PLANS = new Map<Struct, Plan>();
const EVENT_INDEX = new Map<string, number>();

function planOf(s: Struct): Plan {
  let plan = PLANS.get(s);
  if (plan) return plan;
  plan = { struct: s, names: [], codes: [], of: [], packed: 0, format: "<" };
  PLANS.set(s, plan);
  for (const f of s.fields) {
    if (f.kind === "skip") continue;
    const code = CODE[f.kind];
    plan.names.push(f.name);
    plan.codes.push(code);
    plan.of.push(f.of ? planOf(f.of) : null);
    switch (code) {
      case Code.Int:
      case Code.OInt:
      case Code.OList:
        plan.packed += 4;
        plan.format += "i4";
        break;
      case Code.Num:
      case Code.ONum:
        plan.packed += 8;
        plan.format += "d";
        break;
      case Code.Str:
      case Code.OStr:
        plan.packed += 2;
        plan.format += "I2";
        break;
      case Code.Bool:
      case Code.OBool:
      case Code.OStruct:
        plan.packed += 1;
        plan.format += "B";
        break;
      case Code.List:
      case Code.Nums:
      case Code.Events:
        plan.packed += 4;
        plan.format += "I4";
        break;
      default:
        break;
    }
  }
  return plan;
}

for (const s of STRUCTS) planOf(s);
EVENTS.forEach((s, i) => EVENT_INDEX.set(s.name, i + 1));

type Obj = Record<string, unknown>;

function fail(plan: Plan, name: string, value: unknown, want: string): never {
  throw new Error(`view field ${plan.struct.name}.${name} should be ${want}, got ${JSON.stringify(value)}`);
}

function encodePlan(w: Writer, strings: Interner, plan: Plan, obj: Obj): void {
  w.need(plan.packed);
  const { names, codes } = plan;
  const n = names.length;
  let nested = false;
  for (let i = 0; i < n; i++) {
    const v = obj[names[i]];
    switch (codes[i]) {
      case Code.Int:
        if (typeof v !== "number" || (v | 0) !== v) fail(plan, names[i], v, "a whole number");
        w.i32(v);
        break;
      case Code.OInt:
        if (v === null || v === undefined) w.i32(NIL_INT);
        else {
          if (typeof v !== "number" || (v | 0) !== v) fail(plan, names[i], v, "a whole number or nothing");
          w.i32(v);
        }
        break;
      case Code.Num:
        if (typeof v !== "number") fail(plan, names[i], v, "a number");
        w.f64(v);
        break;
      case Code.ONum:
        w.f64(typeof v === "number" ? v : NaN);
        break;
      case Code.Str:
        if (typeof v !== "string") fail(plan, names[i], v, "a text");
        w.u16(strings.id(v));
        break;
      case Code.OStr:
        w.u16(typeof v === "string" ? strings.id(v) : 0);
        break;
      case Code.Bool:
        w.u8(v === true ? 1 : 0);
        break;
      case Code.OBool:
        w.u8(v === true ? 1 : v === false ? 0 : 2);
        break;
      case Code.OStruct:
        w.u8(v === null || v === undefined ? 0 : 1);
        nested = true;
        break;
      case Code.List:
      case Code.Nums:
      case Code.Events:
        w.u32(Array.isArray(v) ? v.length : 0);
        nested = true;
        break;
      case Code.OList:
        w.i32(Array.isArray(v) ? v.length : -1);
        nested = true;
        break;
      default:
        nested = true;
        break;
    }
  }
  if (!nested) return;
  for (let i = 0; i < n; i++) {
    const code = codes[i];
    if (code < Code.Struct) continue;
    const v = obj[names[i]];
    switch (code) {
      case Code.Struct:
        if (typeof v !== "object" || v === null) fail(plan, names[i], v, "a table");
        encodePlan(w, strings, plan.of[i] as Plan, v as Obj);
        break;
      case Code.OStruct:
        if (v !== null && v !== undefined) encodePlan(w, strings, plan.of[i] as Plan, v as Obj);
        break;
      case Code.List:
      case Code.OList:
        if (Array.isArray(v)) {
          const sub = plan.of[i] as Plan;
          for (let k = 0; k < v.length; k++) encodePlan(w, strings, sub, v[k] as Obj);
        }
        break;
      case Code.Nums:
        if (Array.isArray(v)) {
          w.need(v.length * 8);
          for (let k = 0; k < v.length; k++) w.f64(v[k] as number);
        }
        break;
      case Code.Any:
        writeAny(w, strings, v);
        break;
      case Code.Events:
        if (Array.isArray(v)) for (let k = 0; k < v.length; k++) encodeEvent(w, strings, v[k] as Obj);
        break;
      default:
        break;
    }
  }
}

function encodeEvent(w: Writer, strings: Interner, ev: Obj): void {
  const index = typeof ev.type === "string" ? EVENT_INDEX.get(ev.type) : undefined;
  w.need(1);
  if (index === undefined) {
    // An event type this table does not know yet: it reaches the script as a plain table with all its fields.
    w.u8(0);
    writeAny(w, strings, ev);
    return;
  }
  w.u8(index);
  encodePlan(w, strings, PLANS.get(EVENTS[index - 1]) as Plan, ev);
}

/** Packs a player view. The builds inside it are not packed; the host sends them when they change. */
export function encodeView(w: Writer, strings: Interner, view: unknown): void {
  encodePlan(w, strings, PLANS.get(VIEW) as Plan, view as Obj);
}

// ---- the Lua side -----------------------------------------------------------------------------------------------

function luaKey(name: string): string {
  return /^[A-Za-z_][A-Za-z0-9_]*$/.test(name) ? name : `[${JSON.stringify(name)}]`;
}

function decoderSource(plan: Plan, fn: string, extra: string): string {
  const vars = plan.names.map((_, i) => "a" + i).filter((_, i) => plan.codes[i] !== Code.Struct && plan.codes[i] !== Code.Any);
  const lines: string[] = [];
  lines.push(`${fn} = function(b, p)`);
  if (vars.length > 0) {
    lines.push(`  local ${vars.join(", ")}`);
    lines.push(`  ${vars.join(", ")}, p = U(${JSON.stringify(plan.format)}, b, p)`);
  }
  const scalars: string[] = [];
  const nested: string[] = [];
  plan.names.forEach((name, i) => {
    const a = "a" + i;
    const key = luaKey(name);
    const sub = plan.of[i] ? "d_" + (plan.of[i] as Plan).struct.name : "";
    switch (plan.codes[i]) {
      case Code.Int:
      case Code.Num:
        scalars.push(`${key} = ${a}`);
        break;
      case Code.OInt:
        scalars.push(`${key} = ${a} ~= ${NIL_INT} and ${a} or nil`);
        break;
      case Code.ONum:
        scalars.push(`${key} = ${a} == ${a} and ${a} or nil`);
        break;
      case Code.Str:
      case Code.OStr:
        scalars.push(`${key} = S[${a}]`);
        break;
      case Code.Bool:
        scalars.push(`${key} = ${a} ~= 0`);
        break;
      case Code.OBool:
        scalars.push(`${key} = OB[${a}]`);
        break;
      case Code.Struct:
        nested.push(`  t.${name}, p = ${sub}(b, p)`);
        break;
      case Code.OStruct:
        nested.push(`  if ${a} ~= 0 then t.${name}, p = ${sub}(b, p) end`);
        break;
      case Code.List:
        nested.push(`  do local l = {} for i = 1, ${a} do l[i], p = ${sub}(b, p) end t.${name} = l end`);
        break;
      case Code.OList:
        nested.push(`  if ${a} >= 0 then local l = {} for i = 1, ${a} do l[i], p = ${sub}(b, p) end t.${name} = l end`);
        break;
      case Code.Nums:
        nested.push(`  do local l = {} for i = 1, ${a} do l[i], p = U("<d", b, p) end t.${name} = l end`);
        break;
      case Code.Any:
        nested.push(`  t.${name}, p = ANY(b, p)`);
        break;
      case Code.Events:
        nested.push(`  t.${name}, p = d_events(b, p, ${a})`);
        break;
      default:
        break;
    }
  });
  lines.push(`  local t = { ${extra}${scalars.join(", ")} }`);
  lines.push(...nested);
  lines.push("  return t, p");
  lines.push("end");
  return lines.join("\n");
}

/**
 * Lua source of the decoders: a chunk that takes string.unpack, the table of interned texts, the decoder for
 * values of any shape and string.byte, and returns the decoder of a view.
 */
export function decoderLua(): string {
  const out: string[] = [];
  out.push("local U, S, ANY, BYTE = ...");
  out.push("local OB = { [0] = false, [1] = true }");
  const plain = STRUCTS.filter((s) => !EVENTS.includes(s));
  out.push(`local ${plain.map((s) => "d_" + s.name).join(", ")}, d_events`);
  out.push("local EV = {}");
  EVENTS.forEach((s, i) => {
    out.push(decoderSource(PLANS.get(s) as Plan, `EV[${i + 1}]`, `type = ${JSON.stringify(s.name)}, `));
  });
  out.push("d_events = function(b, p, n)");
  out.push("  local l = {}");
  out.push("  for i = 1, n do");
  out.push("    local f = EV[BYTE(b, p)]");
  out.push("    if f then l[i], p = f(b, p + 1) else l[i], p = ANY(b, p + 1) end");
  out.push("  end");
  out.push("  return l, p");
  out.push("end");
  for (const s of plain) out.push(decoderSource(PLANS.get(s) as Plan, "d_" + s.name, ""));
  out.push("return d_View");
  return out.join("\n");
}

// ---- coverage ---------------------------------------------------------------------------------------------------

function walk(plan: Plan, obj: unknown, path: string, into: Set<string>): void {
  if (typeof obj !== "object" || obj === null) return;
  const known = new Map<string, Field>();
  for (const f of plan.struct.fields) known.set(f.name, f);
  for (const key of Object.keys(obj)) {
    const f = known.get(key);
    if (!f) {
      if (!(key === "type" && EVENT_INDEX.has(plan.struct.name))) into.add(`${path}.${key}`);
      continue;
    }
    const v = (obj as Obj)[key];
    if ((f.kind === "struct" || f.kind === "ostruct") && f.of) walk(planOf(f.of), v, `${path}.${key}`, into);
    else if ((f.kind === "list" || f.kind === "olist") && f.of && Array.isArray(v)) for (const item of v) walk(planOf(f.of), item, `${path}.${key}[]`, into);
    else if (f.kind === "events" && Array.isArray(v)) {
      for (const ev of v as Obj[]) {
        const index = EVENT_INDEX.get(String(ev.type));
        if (index === undefined) into.add(`event type "${String(ev.type)}"`);
        else walk(PLANS.get(EVENTS[index - 1]) as Plan, ev, `event ${String(ev.type)}`, into);
      }
    }
  }
}

/** Fields of a view that this table does not describe (and that a script therefore would not receive). */
export function unknownFields(view: unknown): string[] {
  const out = new Set<string>();
  walk(PLANS.get(VIEW) as Plan, view, "view", out);
  return [...out].sort();
}
