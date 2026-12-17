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

#include "script/schema.h"

#include "script/codec.h"

namespace cl::script {

namespace {
using Row = base::Array<std::variant<std::string, FieldKind, base::Ref<Struct>>>;
struct Plan;
}  // namespace

static base::Ref<Struct> struct_(std::string name, std::string doc, base::Array<Row> rows);
static base::Ref<Struct> event(std::string type, std::string doc, base::Array<Row> rows);
static base::Ref<Plan> planOf(base::Ref<Struct> s);
static void fail(base::Ref<Plan> plan, std::string name, base::Json value, std::string want);
static void encodePlan(base::Ref<Writer> w, base::Ref<Interner> strings, base::Ref<Plan> plan, base::Json obj);
static void encodeEvent(base::Ref<Writer> w, base::Ref<Interner> strings, base::Json ev);
static std::string luaKey(std::string name);
static std::string decoderSource(base::Ref<Plan> plan, std::string fn, std::string extra);
static void walk(base::Ref<Plan> plan, base::Json obj, std::string path, base::Set<std::string> into);

static base::Ref<Struct> struct_(std::string name, std::string doc, base::Array<Row> rows) {
  return base::make<Struct>(
      {.name = name, .doc = doc, .fields = rows.map([](Row r) {
         return r.length() == 4
                    ? base::make<Field>({.name = std::get<std::string>(r[0]),
                                         .kind = std::get<FieldKind>(r[1]),
                                         .of = std::get<base::Ref<Struct>>(r[2]),
                                         .doc = std::get<std::string>(r[3])})
                    : base::make<Field>({.name = std::get<std::string>(r[0]), .kind = std::get<FieldKind>(r[1]), .doc = std::get<std::string>(r[2])});
       })});
}

// ---- shared parts -----------------------------------------------------------------------------------------------

base::Ref<Struct> EFFECT() {
  static thread_local const auto value =
      struct_("Effect", "A status on a unit you can see.",
              {
                  {"kind", FieldKind::str, "slow, haste, stun, root, airborne, buff, debuff, shield, dot, hot, stack, reveal or empower."},
                  {"name", FieldKind::str, "buff, debuff: the stat. stack: the stack's name, if its owner is yours or in sight. Otherwise \"\"."},
                  {"value", FieldKind::num, "Slow or haste share, stat amount, shield left, stack count, attacks left."},
                  {"ticksLeft", FieldKind::oint, "Ticks until it ends; nil for a status without an end."},
                  {"hostile", FieldKind::bool_, "Put there by the other team than the unit's own."},
              });
  return value;
}

base::Ref<Struct> CASTING() {
  static thread_local const auto value = struct_("Casting", "A wind-up or channel in progress.",
                                                 {
                                                     {"program", FieldKind::str, "Program id from the caster's public build."},
                                                     {"kind", FieldKind::str, "\"windup\" or \"channel\"."},
                                                     {"ticksLeft", FieldKind::int_, "Ticks until it ends."},
                                                     {"x", FieldKind::onum, "Aim point of an aimed cast; nil for casts on units and unaimed ones."},
                                                     {"y", FieldKind::onum, "See x."},
                                                 });
  return value;
}

base::Ref<Struct> PROGRAM_STATE() {
  static thread_local const auto value =
      struct_("ProgramState", "Run-time state of one Program of yours or of an ally.",
              {
                  {"id", FieldKind::str, "Program id."},
                  {"charges", FieldKind::int_, "Charges held."},
                  {"maxCharges", FieldKind::int_, "Largest number of charges."},
                  {"fill", FieldKind::num, "Progress toward the next charge, 0 to 1."},
                  {"stage", FieldKind::int_, "Recast: number of the stage that can be cast next; 0 if none is pending."},
                  {"stageTicksLeft", FieldKind::int_, "Recast: ticks left to cast that stage."},
                  {"on", FieldKind::bool_, "Toggle: currently on."},
                  {"borrowed", FieldKind::any, "Your temporary copied Program definition, or nil."},
                  {"sellLockedUntil", FieldKind::oint, "Tick when you can sell this Program, or nil for allies."},
              });
  return value;
}

base::Ref<Struct> POINT() {
  static thread_local const auto value = struct_("Point", "A place on the map, in metres.",
                                                 {
                                                     {"x", FieldKind::num, "Metres from the left edge."},
                                                     {"y", FieldKind::num, "Metres from the top edge."},
                                                 });
  return value;
}

base::Ref<Struct> BUFF() {
  static thread_local const auto value = struct_(
      "Buff", "A camp buff on an Operative you see, or the buff a pickup holds.",
      {
          {"name", FieldKind::str, "\"ESCORT\", \"BITE\" or \"OVERCLOCK\"."},
          {"ticksLeft", FieldKind::int_, "Operative: ticks until the buff ends. Pickup: ticks the buff would last on whoever collects it now."},
      });
  return value;
}

base::Ref<Struct> OBJECTIVE() {
  static thread_local const auto value =
      struct_("Objective",
              "The Relay or the Wrecker. Both are listed for both teams; what the game announces is always known, a capture in progress only while "
              "you see the Relay.",
              {
                  {"id", FieldKind::str, "Id on the map: \"relay\" or \"wrecker\"."},
                  {"type", FieldKind::str, "\"relay\" or \"wrecker\"."},
                  {"x", FieldKind::num, "Position in metres (the Wrecker: its pit)."},
                  {"y", FieldKind::num, "Position in metres."},
                  {"radius", FieldKind::num, "Body radius in metres."},
                  {"entityId", FieldKind::int_, "Handle of its entity. The Wrecker is attacked under this handle while you see it."},
                  {"visible", FieldKind::bool_, "Your team sees it right now."},
                  {"up", FieldKind::bool_, "Public. Relay: it can be captured (the match is past its start time). Wrecker: it stands in its pit."},
                  {"owner", FieldKind::ostr, "Public. Relay: the team that holds it. Wrecker: the team that took it last. nil: nobody."},
                  {"lockedUntilTick", FieldKind::oint, "Public, Relay: tick until which it cannot be captured; nil when it can."},
                  {"captureRadius", FieldKind::num, "Relay: metres around it within which an Operative counts for a capture; 0 for the Wrecker."},
                  {"capturingTeam", FieldKind::ostr, "Relay, only while visible: the team whose capture is in progress."},
                  {"captureProgress", FieldKind::onum, "Relay, only while visible: progress of that capture, 0 to 1."},
                  {"respawnTick", FieldKind::oint, "Public, Wrecker: tick at which it stands in its pit again; nil while it is up."},
                  {"lane", FieldKind::ostr, "Public, Wrecker: the lane the mech of the last take was sent to."},
              });
  return value;
}

// ---- the view ---------------------------------------------------------------------------------------------------

base::Ref<Struct> ENTITY() {
  static thread_local const auto value = struct_(
      "Entity", "A unit, shot or pickup your team sees right now. Structures and zones have their own lists.",
      {
          {"id", FieldKind::int_, "Handle: your team's number for this thing. Commands name targets by handle."},
          {"kind", FieldKind::str, "\"operative\", \"drone\", \"neutral\", \"projectile\", \"pickup\" or \"sensor\" (a Sensor of the ESCORT buff)."},
          {"subtype", FieldKind::str,
           "Drones: \"melee\", \"ranged\", \"siege\" or \"wrecker\" (the mech of a taken Wrecker). Neutrals: the camp type, \"relay\" or "
           "\"wrecker\". Shots: \"attack\", \"program\" or \"homing\". Pickups: the buff."},
          {"team", FieldKind::str, "\"A\", \"B\" or \"N\" (neutral)."},
          {"x", FieldKind::num, "Position in metres."},
          {"y", FieldKind::num, "Position in metres."},
          {"radius", FieldKind::num, "Body radius in metres."},
          {"integrity", FieldKind::num, "Current Integrity."},
          {"maxIntegrity", FieldKind::num, "Maximum Integrity."},
          {"seat", FieldKind::int_, "Seat of the player for Operatives, otherwise -1."},
          {"lane", FieldKind::ostr, "Lane id for Drones, otherwise nil."},
          {"targetId", FieldKind::oint, "What the unit is attacking, if you see that target. Always nil for enemy Operatives."},
          {"sourceId", FieldKind::oint, "Shots: who fired it, if you see the attacker. Sensors: the Operative they circle, if you see it."},
          {"inert", FieldKind::bool_, "Cannot be attacked: the Relay (it is held by standing at it)."},
          {"shield", FieldKind::num, "Sum of the unit's shields."},
          {"moveSpeed", FieldKind::num, "Current movement speed in metres per second; 0 for things that do not walk."},
          {"effects", FieldKind::list, EFFECT(), "Statuses on the unit."},
          {"disabled", FieldKind::bool_, "Cannot act: stunned, knocked up or being pushed."},
          {"rooted", FieldKind::bool_, "Cannot walk."},
          {"casting", FieldKind::ostruct, CASTING(), "Operatives: wind-up or channel in progress."},
          {"vx", FieldKind::num, "Shots of Programs: velocity in metres per second; otherwise 0."},
          {"vy", FieldKind::num, "See vx."},
          {"rangeLeft", FieldKind::num, "Shots of Programs: metres left to fly; otherwise 0."},
          {"program", FieldKind::ostr, "Shots: id of the Program behind it, if you see its owner."},
          {"vision", FieldKind::num, "Your team's units: radius within which this unit sees for the team; otherwise 0."},
          {"hidden", FieldKind::bool_, "Your team's Operatives: no enemy sees it while it is in cover, smoke or stealth; otherwise false."},
          {"buffs", FieldKind::list, BUFF(), "Operatives: the camp buffs it holds. Pickups: the one buff it holds. Otherwise empty."},
          {"expiresIn", FieldKind::int_, "Pickups: ticks until it disappears; otherwise 0."},
          {"detects", FieldKind::bool_, "Your team's Sensors: also sees into cover and reveals hidden traps in its whole radius."},
          {"attackCharge", FieldKind::num,
           "Operatives: normalized weapon-charge progress (0 to 1) for charged attack passives and empowered attacks; 0 otherwise."},
      });
  return value;
}

base::Ref<Struct> ZONE() {
  static thread_local const auto value =
      struct_("Zone",
              "An area on the ground your team sees: a zone, an announced hit (telegraph), a trap, or a field object such as a wall segment, a "
              "barrier or a portal pad.",
              {
                  {"id", FieldKind::int_, "Handle."},
                  {"kind", FieldKind::str,
                   "\"zone\", \"telegraph\" (a delayed hit that has not landed yet), \"trap\", \"barrier\", \"portal\", \"wall\", \"pickup\", "
                   "\"smoke\", \"brush\" or \"time_stop\"."},
                  {"team", FieldKind::str, "\"A\", \"B\" or \"N\"."},
                  {"x", FieldKind::num, "Centre in metres."},
                  {"y", FieldKind::num, "Centre in metres."},
                  {"radius", FieldKind::num, "Radius in metres."},
                  {"ticksLeft", FieldKind::oint, "Ticks until it ends (telegraph: until it hits); nil for an aura without an end."},
                  {"follows", FieldKind::bool_, "Follows its owner (an aura)."},
                  {"stopsMove", FieldKind::str,
                   "Whose walking, dashes and pushes it stops: \"none\", \"all\", or \"enemy\" (every team but `team`). Walls and Enclosures."},
                  {"stopsShots", FieldKind::str,
                   "Whose projectiles it stops: \"none\", \"all\", or \"enemy\" (every team but `team`). Walls, Enclosures and projectile barriers."},
                  {"sourceId", FieldKind::oint, "Handle of the owner, if you see the owner."},
                  {"program", FieldKind::ostr, "Id of the Program behind it, if you see its owner."},
              });
  return value;
}

base::Ref<Struct> STRUCTURE() {
  static thread_local const auto value =
      struct_("Structure", "A Node, Gate or Core. All structures of the map are listed; their public state is always known.",
              {
                  {"id", FieldKind::int_, "Handle."},
                  {"mapId", FieldKind::str, "Id on the map, for example \"B.top.gate\"."},
                  {"team", FieldKind::str, "\"A\" or \"B\"."},
                  {"kind", FieldKind::str, "\"outer\", \"middle\", \"gate\" or \"core\"."},
                  {"lane", FieldKind::ostr, "Lane id, nil for the Core."},
                  {"x", FieldKind::num, "Position in metres."},
                  {"y", FieldKind::num, "Position in metres."},
                  {"radius", FieldKind::num, "Body radius in metres."},
                  {"attackRange", FieldKind::num, "Range of its attack in metres."},
                  {"status", FieldKind::str, "Public: \"up\", \"down\" (a Gate that will recharge) or \"destroyed\"."},
                  {"vulnerable", FieldKind::bool_, "Public: can be damaged right now."},
                  {"backOnlineTick", FieldKind::oint, "Public: tick at which a downed Gate comes back."},
                  {"visible", FieldKind::bool_, "Your team sees it right now. Integrity and target are known only then."},
                  {"integrity", FieldKind::onum, "Current Integrity while visible, else nil."},
                  {"maxIntegrity", FieldKind::num, "Maximum Integrity."},
                  {"targetId", FieldKind::oint, "What it is shooting at, if you see both."},
                  {"vision", FieldKind::num, "Your team's standing structures: vision radius; otherwise 0."},
              });
  return value;
}

base::Ref<Struct> PLAYER() {
  static thread_local const auto value = struct_(
      "Player", "One entry per seat. Kills, deaths, assists and builds are public; the rest is known for allies only.",
      {
          {"seat", FieldKind::int_, "Seat number."},
          {"team", FieldKind::str, "\"A\" or \"B\"."},
          {"entityId", FieldKind::int_, "Handle of the player's Operative."},
          {"kills", FieldKind::int_, "Kills."},
          {"deaths", FieldKind::int_, "Deaths."},
          {"assists", FieldKind::int_, "Assists."},
          {"build", FieldKind::skip, "Public: { augments = { id = level }, programs = { definitions } }. Read-only; copy it before changing it."},
          {"credits", FieldKind::onum, "Allies only."},
          {"lastHits", FieldKind::oint, "Allies only."},
          {"alive", FieldKind::obool, "Allies only."},
          {"respawnTick", FieldKind::oint, "Allies only: tick of the respawn while dead."},
          {"buildPrice", FieldKind::num, "Public: P(E) of the equipped build in Credits."},
          {"programs", FieldKind::olist, PROGRAM_STATE(), "Allies only: charges and recast state per Program."},
      });
  return value;
}

base::Ref<Struct> SELF() {
  static thread_local const auto value =
      struct_("Self", "Your own Operative in full.",
              {
                  {"id", FieldKind::int_, "Handle of your Operative."},
                  {"seat", FieldKind::int_, "Your seat."},
                  {"team", FieldKind::str, "\"A\" or \"B\"."},
                  {"x", FieldKind::num, "Position in metres."},
                  {"y", FieldKind::num, "Position in metres."},
                  {"radius", FieldKind::num, "Body radius in metres."},
                  {"alive", FieldKind::bool_, "False while you wait for the respawn."},
                  {"integrity", FieldKind::num, "Current Integrity."},
                  {"maxIntegrity", FieldKind::num, "Maximum Integrity."},
                  {"credits", FieldKind::num, "Credits you hold."},
                  {"build", FieldKind::skip, "Your build: { augments, programs }. Read-only; cyberlane.build() gives a copy to change."},
                  {"attackDamage", FieldKind::num, "Damage of a basic attack before the target's Plating."},
                  {"attackRange", FieldKind::num, "Metres from your centre to the target's edge."},
                  {"attackCooldown", FieldKind::num, "Ticks between two attacks."},
                  {"attackReadyIn", FieldKind::num, "Ticks until the next attack is ready; 0 = ready."},
                  {"moveSpeed", FieldKind::num, "Metres per second."},
                  {"visionRange", FieldKind::num, "Metres."},
                  {"plating", FieldKind::num, "Defence against Kinetic damage."},
                  {"firewall", FieldKind::num, "Defence against Tech damage."},
                  {"inBase", FieldKind::bool_, "Standing in your base."},
                  {"inCover", FieldKind::bool_, "Standing in a cover patch."},
                  {"hidden", FieldKind::bool_,
                   "No enemy sees you while you are in cover, smoke or stealth (an attack or cast from cover shows you for 2 s)."},
                  {"canShop", FieldKind::bool_, "A purchase would be accepted now (in your base, or dead)."},
                  {"respawnIn", FieldKind::num, "Ticks until the respawn; 0 while alive."},
                  {"order", FieldKind::str,
                   "Standing order: \"none\", \"move\" or \"attack\". With \"none\" your Operative stands guard: it attacks enemies in attack range "
                   "and answers whoever damages it, at most balance.operative.guard.leash metres from its place, and an \"attack\" you did not order "
                   "is that. After `stop` it holds until its next move, attack or attack-move."},
                  {"targetId", FieldKind::oint, "Handle of the unit you are ordered to attack, if you see it."},
                  {"moving", FieldKind::bool_, "Walking along a route."},
                  {"bandwidth", FieldKind::num, "Current Bandwidth."},
                  {"maxBandwidth", FieldKind::num, "Maximum Bandwidth."},
                  {"energy", FieldKind::num, "Current Energy."},
                  {"maxEnergy", FieldKind::num, "Maximum Energy."},
                  {"compute", FieldKind::num, "Compute, the scaling stat of Programs."},
                  {"shield", FieldKind::num, "Sum of your shields."},
                  {"effects", FieldKind::list, EFFECT(), "Statuses on you."},
                  {"disabled", FieldKind::bool_, "Cannot act: stunned, knocked up or being pushed."},
                  {"rooted", FieldKind::bool_, "Cannot walk."},
                  {"casting", FieldKind::ostruct, CASTING(), "Your wind-up or channel in progress."},
                  {"programs", FieldKind::list, PROGRAM_STATE(), "Charges and recast state of your Programs."},
                  {"revision", FieldKind::int_, "Build revision; a purchase can be bound to it."},
                  {"buildPrice", FieldKind::num, "P(E) of your equipped build in Credits."},
                  {"route", FieldKind::nums, "Your remaining route as x, y, x, y, ..., next waypoint first; empty while standing."},
                  {"attackMove", FieldKind::ostruct, POINT(), "The point an attack-move walks to while one is in progress."},
                  {"buffs", FieldKind::list, BUFF(), "The camp buffs you hold."},
                  {"regen", FieldKind::num, "Integrity regenerated per second."},
                  {"bandwidthRegen", FieldKind::num, "Bandwidth regenerated per second."},
                  {"energyRegen", FieldKind::num, "Energy regenerated per second."},
                  {"projectileSpeed", FieldKind::num, "Basic-attack projectile speed in metres per second."},
                  {"resilience", FieldKind::num, "Control resilience in percentage points (0 to 50)."},
                  {"critChance", FieldKind::num, "Basic-attack critical strike chance in percentage points (0 to 100)."},
                  {"lifesteal", FieldKind::num, "Body-stat lifesteal in percentage points (0 to 30)."},
                  {"kineticPen", FieldKind::num, "Plating penetration for Kinetic damage in percentage points (0 to 45)."},
                  {"techPen", FieldKind::num, "Firewall penetration for Tech damage in percentage points (0 to 45)."},
                  {"healPower", FieldKind::num, "Heal and shield power amplification in percentage points (0 to 60)."},
                  {"rechargeHaste", FieldKind::num, "Program recharge speed haste in percentage points (0 to 60)."},
              });
  return value;
}

// ---- events -----------------------------------------------------------------------------------------------------

static base::Ref<Struct> event(std::string type, std::string doc, base::Array<Row> rows) {
  return struct_(type, doc, base::Array<Row>{{"tick", FieldKind::int_, "Tick at which it happened."}}.concat(rows));
}

base::Array<base::Ref<Struct>> EVENTS() {
  static thread_local const base::Array<base::Ref<Struct>> value = {
      event("damage", "A unit you see took damage.",
            {
                {"target", FieldKind::int_, "Handle of the unit hit."},
                {"attacker", FieldKind::oint, "Handle of the attacker, if you see it."},
                {"amount", FieldKind::num, "Integrity lost."},
                {"damageType", FieldKind::str, "\"kinetic\", \"tech\" or \"override\"."},
                {"sourceKind", FieldKind::str, "What dealt it: basicAttack, program, drone, structure, neutral."},
                {"program", FieldKind::ostr, "Id of the Program that dealt it; only together with the attacker."},
                {"absorbed", FieldKind::onum, "Part of the damage a shield took."},
                {"critical", FieldKind::obool, "True for a critical basic attack when you see the attacker."},
            }),
      event("attack", "A unit you see launched a basic attack.",
            {
                {"attacker", FieldKind::int_, "Handle of the attacker."},
                {"target", FieldKind::oint, "Handle of the target, if you see it."},
                {"extraTargets", FieldKind::any, "Optional list of handles of visible secondary targets struck by a split volley on this attack."},
            }),
      event("attackArc", "A chaining arc (`del.chain`) jumped across one or more units you see.",
            {
                {"attacker", FieldKind::oint, "Handle of the attacker, if you see it."},
                {"targets", FieldKind::nums, "Ordered handles of the visible units hit by the chain."},
                {"program", FieldKind::ostr, "Id of the Program behind the chain; only together with the attacker."},
            }),
      event("death", "A unit you see died.", {{"entity", FieldKind::int_, "Handle."}}),
      event("respawn", "An Operative you see respawned.", {{"entity", FieldKind::int_, "Handle."}}),
      event("kill", "Public kill feed: an Operative was killed.",
            {
                {"victimSeat", FieldKind::int_, "Seat of the victim."},
                {"killerSeat", FieldKind::int_, "Seat of the killer, -1 if nobody is credited."},
                {"assistSeats", FieldKind::nums, "Seats that assisted."},
            }),
      event("structure", "Public: a structure changed.",
            {
                {"structure", FieldKind::int_, "Handle of the structure."},
                {"change", FieldKind::str, "\"destroyed\", \"down\" or \"restored\"."},
            }),
      event("wave", "Public: a Drone wave was created.", {{"wave", FieldKind::int_, "Wave counter."}}),
      event("pickup", "A unit you see collected a pickup.",
            {
                {"entity", FieldKind::int_, "Handle of the unit."},
                {"buff", FieldKind::str, "Name of the buff."},
                {"implemented", FieldKind::bool_, "False for a buff that is switched off in the data."},
                {"ticks", FieldKind::oint, "Ticks the buff will last on that unit."},
            }),
      event("objective", "Public: the Relay changed hands, or the Wrecker returned to its pit or was taken.",
            {
                {"objective", FieldKind::str, "\"relay\" or \"wrecker\"."},
                {"change", FieldKind::str, "\"captured\" (Relay), \"spawned\" or \"taken\" (Wrecker)."},
                {"team", FieldKind::ostr, "The team that captured or took it; nil for spawned."},
                {"lane", FieldKind::ostr, "taken: the lane the mech will join."},
            }),
      event("credits", "Private: you received Credits.",
            {
                {"amount", FieldKind::num, "Credits."},
                {"reason", FieldKind::str, "Why."},
            }),
      event("lastHit", "Private: you dealt the killing blow on a Drone or neutral.",
            {
                {"target", FieldKind::oint, "Handle of the unit, if your team saw it die."},
                {"kind", FieldKind::str, "\"drone\" or \"neutral\"."},
                {"subtype", FieldKind::str, "Drone or camp type."},
                {"denied", FieldKind::bool_, "It was your own Drone (a deny pays you nothing)."},
                {"credits", FieldKind::num, "What the blow paid you."},
            }),
      event("purchase", "Private: a purchase of yours went through.",
            {
                {"cost", FieldKind::num, "Credits spent."},
                {"refund", FieldKind::onum, "Credits refunded when the new build is cheaper."},
                {"credits", FieldKind::num, "Credits left."},
                {"price", FieldKind::onum, "P(E) of the new build."},
                {"revision", FieldKind::oint, "New build revision."},
            }),
      event("rejected", "Private: the rules core refused a command of yours.",
            {
                {"seq", FieldKind::int_, "Sequence number of the command."},
                {"command", FieldKind::str, "Command type."},
                {"reason", FieldKind::str, "Why, for example outOfRange, noCharge, notVisible, cannotShopHere."},
                {"errors", FieldKind::any, "invalidProgram: the validation messages."},
            }),
      event("matchEnd", "Public: the match is over.", {{"winner", FieldKind::str, "\"A\", \"B\" or \"draw\"."}}),
      event("cast", "An Operative you see cast a Program.",
            {
                {"caster", FieldKind::int_, "Handle of the caster."},
                {"program", FieldKind::str, "Program id from the caster's public build."},
                {"windup", FieldKind::num, "Ticks of wind-up before the effect; 0 = at once."},
                {"aim", FieldKind::str, "What the cast names: \"none\", \"point\", \"ally\" or \"enemy\"."},
                {"target", FieldKind::oint, "The unit named, if you see it."},
                {"x", FieldKind::num, "Aim point (for casts on units: where the target stood, if you see it)."},
                {"y", FieldKind::num, "See x."},
            }),
      event("castEnded", "Private: a wind-up or channel of yours ended without its effect.",
            {
                {"program", FieldKind::str, "Program id."},
                {"reason", FieldKind::str, "Why."},
            }),
      event("heal", "A unit you see was healed.",
            {
                {"target", FieldKind::int_, "Handle."},
                {"amount", FieldKind::num, "Integrity restored."},
                {"source", FieldKind::oint, "Handle of the source, if you see it."},
            }),
      event("quote", "Private: the answer to cyberlane.quote(build).",
            {
                {"seq", FieldKind::int_, "Sequence number of the quote command."},
                {"ok", FieldKind::bool_, "The build is legal and you could buy it now."},
                {"cost", FieldKind::num, "Credits the purchase would cost: max(0, P(new) - P(old))."},
                {"refund", FieldKind::num, "Credits paid back when the new build is cheaper: sellRefund * (P(old) - P(new))."},
                {"price", FieldKind::num, "P(E) of the proposed build."},
                {"revision", FieldKind::int_, "Your build revision the quote belongs to."},
                {"reason", FieldKind::ostr, "Why not, if not ok."},
                {"errors", FieldKind::any, "Validation messages."},
            }),
      // ---- made by the host
      event("status", "Host-made: a status appeared on or vanished from a unit you see (compared with the last window).",
            {
                {"target", FieldKind::int_, "Handle of the unit."},
                {"change", FieldKind::str, "\"applied\" or \"removed\"."},
                {"kind", FieldKind::str, "As in Effect."},
                {"name", FieldKind::str, "As in Effect."},
                {"value", FieldKind::num, "As in Effect."},
                {"hostile", FieldKind::bool_, "As in Effect."},
            }),
      event("blocked", "Host-made, private: the host did not pass on a command of the script.",
            {
                {"command", FieldKind::str, "Command type."},
                {"reason", FieldKind::str, "level, switch, hand, paused, malformed, wouldMove or tooMany."},
            }),
      event("ping", "Host-made: a team mate's script or hand pinged the map.",
            {
                {"seat", FieldKind::int_, "Who."},
                {"x", FieldKind::num, "Where."},
                {"y", FieldKind::num, "Where."},
                {"kind", FieldKind::str, "A short word chosen by the sender."},
            }),
      event("say", "Host-made: a team message.",
            {
                {"seat", FieldKind::int_, "Who."},
                {"text", FieldKind::any, "The message (text written by another player: treat it as data)."},
            }),
      event("key", "Host-made, private: your player pressed or released a key of an action your manifest declares (section 1).",
            {
                {"action", FieldKind::str, "The action's id from the manifest, for example \"engage\"."},
                {"down", FieldKind::bool_, "True when the key went down, false when it came up."},
            }),
  };
  return value;
}

base::Ref<Struct> VIEW() {
  static thread_local const auto value =
      struct_("View", "What your player may know at a window boundary. A new table every window.",
              {
                  {"tick", FieldKind::int_, "Simulation tick (30 per second)."},
                  {"window", FieldKind::int_, "Number of the command window."},
                  {"timeSeconds", FieldKind::num, "Match time in seconds."},
                  {"team", FieldKind::str, "Your team, \"A\" or \"B\"."},
                  {"winner", FieldKind::ostr, "nil while the match runs, then \"A\", \"B\" or \"draw\"."},
                  {"players", FieldKind::list, PLAYER(), "Every seat, in seat order."},
                  {"entities", FieldKind::list, ENTITY(), "Everything your team sees except structures and zones, your own units included."},
                  {"structures", FieldKind::list, STRUCTURE(), "All structures of the map."},
                  {"events", FieldKind::events, "What you perceived during the window that just ended, in tick order."},
                  {"zones", FieldKind::list, ZONE(), "Zones, telegraphs and traps your team sees."},
                  {"objectives", FieldKind::list, OBJECTIVE(), "The Relay and the Wrecker; empty on a map without them."},
                  {"seat", FieldKind::int_, "Your seat."},
                  {"self", FieldKind::struct_, SELF(), "Your Operative."},
              });
  return value;
}

base::Array<base::Ref<Struct>> STRUCTS() {
  static thread_local const auto value = base::Array<base::Ref<Struct>>{EFFECT(), CASTING(), PROGRAM_STATE(), POINT(),  BUFF(), OBJECTIVE(),
                                                                        ENTITY(), ZONE(),    STRUCTURE(),     PLAYER(), SELF()}
                                             .concat(EVENTS())
                                             .concat({VIEW()});
  return value;
}

// ---- encoder ----------------------------------------------------------------------------------------------------

constexpr double NIL_INT = -2147483648;

/** Numeric codes of the field kinds; everything from Struct on has a nested part after the packed one. */
namespace {
enum class Code {
  Int = 0,
  OInt = 1,
  Num = 2,
  ONum = 3,
  Str = 4,
  OStr = 5,
  Bool = 6,
  OBool = 7,
  Struct = 8,
  OStruct = 9,
  List = 10,
  OList = 11,
  Nums = 12,
  Any = 13,
  Events = 14
};
}

static base::Record<Code, FieldKind> CODE() {
  static thread_local const base::Record<Code, FieldKind> value = {
      {FieldKind::int_, Code::Int},       {FieldKind::oint, Code::OInt},       {FieldKind::num, Code::Num},       {FieldKind::onum, Code::ONum},
      {FieldKind::str, Code::Str},        {FieldKind::ostr, Code::OStr},       {FieldKind::bool_, Code::Bool},    {FieldKind::obool, Code::OBool},
      {FieldKind::struct_, Code::Struct}, {FieldKind::ostruct, Code::OStruct}, {FieldKind::list, Code::List},     {FieldKind::olist, Code::OList},
      {FieldKind::nums, Code::Nums},      {FieldKind::any, Code::Any},         {FieldKind::events, Code::Events},
  };
  return value;
}

namespace {
struct Plan {
  base::Ref<Struct> struct_;
  base::Array<std::string> names;
  base::Array<Code> codes;
  base::Array<base::Null<base::Ref<Plan>>> of;
  /** Bytes of the packed part: one number or marker per field. */
  double packed;
  /** string.unpack format of the packed part. */
  std::string format;
};
CL_FIELDS(Plan, struct_, names, codes, of, packed, format);
}  // namespace

static base::Map<base::Ref<Struct>, base::Ref<Plan>> PLANS() {
  static thread_local const base::Map<base::Ref<Struct>, base::Ref<Plan>> value;
  return value;
}

static base::Map<std::string, double> EVENT_INDEX() {
  static thread_local const base::Map<std::string, double> value;
  return value;
}

static base::Ref<Plan> planOf(base::Ref<Struct> s) {
  auto plan = PLANS().get(s);
  if (plan) return *plan;
  plan = base::make<Plan>({.struct_ = s, .names = {}, .codes = {}, .of = {}, .packed = 0, .format = "<"});
  PLANS().set(s, *plan);
  for (const auto& f : s->fields) {
    if (f->kind == FieldKind::skip) continue;
    const auto code = CODE()[f->kind];
    plan->names.push(f->name);
    plan->codes.push(code);
    plan->of.push(f->of ? base::Null<base::Ref<Plan>>(planOf(*f->of)) : base::none);
    switch (code) {
      case Code::Int:
      case Code::OInt:
      case Code::OList:
        plan->packed += 4;
        plan->format += "i4";
        break;
      case Code::Num:
      case Code::ONum:
        plan->packed += 8;
        plan->format += "d";
        break;
      case Code::Str:
      case Code::OStr:
        plan->packed += 2;
        plan->format += "I2";
        break;
      case Code::Bool:
      case Code::OBool:
      case Code::OStruct:
        plan->packed += 1;
        plan->format += "B";
        break;
      case Code::List:
      case Code::Nums:
      case Code::Events:
        plan->packed += 4;
        plan->format += "I4";
        break;
      default:
        break;
    }
  }
  return *plan;
}

static thread_local const bool initialized = [] {
  for (const auto& s : STRUCTS()) planOf(s);
  EVENTS().forEach([](base::Ref<Struct> s, double i) { EVENT_INDEX().set(s->name, i + 1); });
  return true;
}();

namespace {
using Obj = base::Json;
}

static void fail(base::Ref<Plan> plan, std::string name, base::Json value, std::string want) {
  throw base::Error(base::cat("view field ", plan->struct_->name, ".", name, " should be ", want, ", got ", value.stringify()));
}

static void encodePlan(base::Ref<Writer> w, base::Ref<Interner> strings, base::Ref<Plan> plan, Obj obj) {
  w->need(plan->packed);
  const auto names = plan->names;
  const auto codes = plan->codes;
  const auto n = names.length();
  bool nested = false;
  for (double i = 0; i < n; i++) {
    const auto v = obj.isObject() || obj.isNullish() ? obj[names[i]] : base::Json{};
    switch (codes[i]) {
      case Code::Int:
        if (!v.isNumber() || base::bitOr(v.asNumber(), 0) != v.asNumber()) fail(plan, names[i], v, "a whole number");
        w->i32(v.asNumber());
        break;
      case Code::OInt:
        if (v.isNullish())
          w->i32(NIL_INT);
        else {
          if (!v.isNumber() || base::bitOr(v.asNumber(), 0) != v.asNumber()) fail(plan, names[i], v, "a whole number or nothing");
          w->i32(v.asNumber());
        }
        break;
      case Code::Num:
        if (!v.isNumber()) fail(plan, names[i], v, "a number");
        w->f64(v.asNumber());
        break;
      case Code::ONum:
        w->f64(v.isNumber() ? v.asNumber() : base::NaN);
        break;
      case Code::Str:
        if (!v.isString()) fail(plan, names[i], v, "a text");
        w->u16(strings->id(v.asString()));
        break;
      case Code::OStr:
        w->u16(v.isString() ? strings->id(v.asString()) : 0);
        break;
      case Code::Bool:
        w->u8(v == true ? 1 : 0);
        break;
      case Code::OBool:
        w->u8(v == true ? 1 : v == false ? 0 : 2);
        break;
      case Code::OStruct:
        w->u8(v.isNullish() ? 0 : 1);
        nested = true;
        break;
      case Code::List:
      case Code::Nums:
      case Code::Events:
        w->u32(v.isArray() ? v.asArray().length() : 0);
        nested = true;
        break;
      case Code::OList:
        w->i32(v.isArray() ? v.asArray().length() : -1);
        nested = true;
        break;
      default:
        nested = true;
        break;
    }
  }
  if (!nested) return;
  for (double i = 0; i < n; i++) {
    const auto code = codes[i];
    if (code < Code::Struct) continue;
    const auto v = obj.isObject() || obj.isNullish() ? obj[names[i]] : base::Json{};
    switch (code) {
      case Code::Struct:
        if (v.typeOf() != "object" || v.isNull()) fail(plan, names[i], v, "a table");
        encodePlan(w, strings, *plan->of[i], v);
        break;
      case Code::OStruct:
        if (!v.isNullish()) encodePlan(w, strings, *plan->of[i], v);
        break;
      case Code::List:
      case Code::OList:
        if (v.isArray()) {
          const auto sub = *plan->of[i];
          for (double k = 0; k < v.asArray().length(); k++) encodePlan(w, strings, sub, v[k]);
        }
        break;
      case Code::Nums:
        if (v.isArray()) {
          w->need(v.asArray().length() * 8);
          for (double k = 0; k < v.asArray().length(); k++)
            w->f64(v[k].isNumber() ? v[k].asNumber() : v[k].isBool() ? (v[k].asBool() ? 1 : 0) : v[k].isNull() ? 0 : base::toNumber(base::str(v[k])));
        }
        break;
      case Code::Any:
        writeAny(w, strings, v);
        break;
      case Code::Events:
        if (v.isArray())
          for (double k = 0; k < v.asArray().length(); k++) encodeEvent(w, strings, v[k]);
        break;
      default:
        break;
    }
  }
}

static void encodeEvent(base::Ref<Writer> w, base::Ref<Interner> strings, Obj ev) {
  const auto index = (ev.isObject() || ev.isNullish()) && ev["type"].isString() ? EVENT_INDEX().get(ev["type"].asString()) : base::Opt<double>{};
  w->need(1);
  if (!index.has()) {
    // An event type this table does not know yet: it reaches the script as a plain table with all its fields.
    w->u8(0);
    writeAny(w, strings, ev);
    return;
  }
  w->u8(*index);
  encodePlan(w, strings, *PLANS().get(EVENTS()[*index - 1]), ev);
}

/** Packs a player view. The builds inside it are not packed; the host sends them when they change. */
void encodeView(base::Ref<Writer> w, base::Ref<Interner> strings, base::Json view) {
  (void)initialized;
  encodePlan(w, strings, *PLANS().get(VIEW()), view);
}

// ---- the Lua side -----------------------------------------------------------------------------------------------

static std::string luaKey(std::string name) {
  return base::RegExp("^[A-Za-z_][A-Za-z0-9_]*$").test(name) ? name : base::cat("[", base::stringify(name), "]");
}

static std::string decoderSource(base::Ref<Plan> plan, std::string fn, std::string extra) {
  const auto vars = plan->names.map([](std::string, double i) { return base::cat("a", i); }).filter([&](std::string, double i) {
    return plan->codes[i] != Code::Struct && plan->codes[i] != Code::Any;
  });
  const base::Array<std::string> lines;
  lines.push(base::cat(fn, " = function(b, p)"));
  if (vars.length() > 0) {
    lines.push(base::cat("  local ", vars.join(", ")));
    lines.push(base::cat("  ", vars.join(", "), ", p = U(", base::stringify(plan->format), ", b, p)"));
  }
  const base::Array<std::string> scalars;
  const base::Array<std::string> nested;
  plan->names.forEach([&](std::string name, double i) {
    const auto a = base::cat("a", i);
    const auto key = luaKey(name);
    const auto sub = plan->of[i] ? "d_" + plan->of[i]->struct_->name : "";
    switch (plan->codes[i]) {
      case Code::Int:
      case Code::Num:
        scalars.push(base::cat(key, " = ", a));
        break;
      case Code::OInt:
        scalars.push(base::cat(key, " = ", a, " ~= ", NIL_INT, " and ", a, " or nil"));
        break;
      case Code::ONum:
        scalars.push(base::cat(key, " = ", a, " == ", a, " and ", a, " or nil"));
        break;
      case Code::Str:
      case Code::OStr:
        scalars.push(base::cat(key, " = S[", a, "]"));
        break;
      case Code::Bool:
        scalars.push(base::cat(key, " = ", a, " ~= 0"));
        break;
      case Code::OBool:
        scalars.push(base::cat(key, " = OB[", a, "]"));
        break;
      case Code::Struct:
        nested.push(base::cat("  t.", name, ", p = ", sub, "(b, p)"));
        break;
      case Code::OStruct:
        nested.push(base::cat("  if ", a, " ~= 0 then t.", name, ", p = ", sub, "(b, p) end"));
        break;
      case Code::List:
        nested.push(base::cat("  do local l = {} for i = 1, ", a, " do l[i], p = ", sub, "(b, p) end t.", name, " = l end"));
        break;
      case Code::OList:
        nested.push(base::cat("  if ", a, " >= 0 then local l = {} for i = 1, ", a, " do l[i], p = ", sub, "(b, p) end t.", name, " = l end"));
        break;
      case Code::Nums:
        nested.push(base::cat("  do local l = {} for i = 1, ", a, " do l[i], p = U(\"<d\", b, p) end t.", name, " = l end"));
        break;
      case Code::Any:
        nested.push(base::cat("  t.", name, ", p = ANY(b, p)"));
        break;
      case Code::Events:
        nested.push(base::cat("  t.", name, ", p = d_events(b, p, ", a, ")"));
        break;
      default:
        break;
    }
  });
  lines.push(base::cat("  local t = { ", extra, scalars.join(", "), " }"));
  for (const auto& line : nested) lines.push(line);
  lines.push("  return t, p");
  lines.push("end");
  return lines.join("\n");
}

/**
 * Lua source of the decoders: a chunk that takes string.unpack, the table of interned texts, the decoder for
 * values of any shape and string.byte, and returns the decoder of a view.
 */
std::string decoderLua() {
  (void)initialized;
  const base::Array<std::string> out;
  out.push("local U, S, ANY, BYTE = ...");
  out.push("local OB = { [0] = false, [1] = true }");
  const auto plain = STRUCTS().filter([](base::Ref<Struct> s) { return !EVENTS().includes(s); });
  out.push(base::cat("local ", plain.map([](base::Ref<Struct> s) { return "d_" + s->name; }).join(", "), ", d_events"));
  out.push("local EV = {}");
  EVENTS().forEach([&](base::Ref<Struct> s, double i) {
    out.push(decoderSource(*PLANS().get(s), base::cat("EV[", i + 1, "]"), base::cat("type = ", base::stringify(s->name), ", ")));
  });
  out.push("d_events = function(b, p, n)");
  out.push("  local l = {}");
  out.push("  for i = 1, n do");
  out.push("    local f = EV[BYTE(b, p)]");
  out.push("    if f then l[i], p = f(b, p + 1) else l[i], p = ANY(b, p + 1) end");
  out.push("  end");
  out.push("  return l, p");
  out.push("end");
  for (const auto& s : plain) out.push(decoderSource(*PLANS().get(s), "d_" + s->name, ""));
  out.push("return d_View");
  return out.join("\n");
}

// ---- coverage ---------------------------------------------------------------------------------------------------

static void walk(base::Ref<Plan> plan, base::Json obj, std::string path, base::Set<std::string> into) {
  if (obj.typeOf() != "object" || obj.isNull()) return;
  const base::Map<std::string, base::Ref<Field>> known;
  for (const auto& f : plan->struct_->fields) known.set(f->name, f);
  for (const auto& key : obj.isArray() ? obj.asArray().map([](base::Json, double i) { return base::str(i); }) : obj.asObject().keys()) {
    const auto f = known.get(key);
    if (!f) {
      if (!(key == "type" && EVENT_INDEX().has(plan->struct_->name))) into.add(base::cat(path, ".", key));
      continue;
    }
    const auto v = obj[key];
    if ((f->kind == FieldKind::struct_ || f->kind == FieldKind::ostruct) && f->of)
      walk(planOf(*f->of), v, base::cat(path, ".", key), into);
    else if ((f->kind == FieldKind::list || f->kind == FieldKind::olist) && f->of && v.isArray())
      for (const auto& item : v.asArray()) walk(planOf(*f->of), item, base::cat(path, ".", key, "[]"), into);
    else if (f->kind == FieldKind::events && v.isArray()) {
      for (const auto& ev : v.asArray()) {
        const auto index = EVENT_INDEX().get(base::str(ev.isObject() || ev.isNullish() ? ev["type"] : base::Json{}));
        if (!index.has())
          into.add(base::cat("event type \"", base::str(ev.isObject() || ev.isNullish() ? ev["type"] : base::Json{}), "\""));
        else
          walk(*PLANS().get(EVENTS()[*index - 1]), ev, base::cat("event ", base::str(ev["type"])), into);
      }
    }
  }
}

/** Fields of a view that this table does not describe (and that a script therefore would not receive). */
base::Array<std::string> unknownFields(base::Json view) {
  (void)initialized;
  const base::Set<std::string> out;
  walk(*PLANS().get(VIEW()), view, "view", out);
  return out.values().toArray().sort();
}

}  // namespace cl::script
