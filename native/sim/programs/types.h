// Shared shapes of the Program system: definitions, block specs, and compiled Programs.
// Runtime execution, status, world-object, and pricing types live in runtimeTypes.ts and are re-exported here.
#pragma once

#include "base/base.h"
#include "sim/programs/runtimeTypes.h"

namespace cl::sim {

struct MatchContext;
struct Entity;
struct World;
struct RechargeEvent;

struct CNode;
struct CompiledProgram;
CL_ENUM_DECLARED(ProgramKind);
CL_ENUM_DECLARED(AimKind);

// Of sim/programs/scaling.h, which includes this header for `ParamSpec`: its alias is repeated here word for word,
// because a header cannot include the one that includes it (the way out chosen for this circle).
CL_ENUM_DECLARED(BodyScaleKey);
using NodeScaleMap = base::Record<base::Record<double, BodyScaleKey>>;

/** The pair every resolver works on: the immutable match context and the mutable world. */
struct Rt {
  base::Ref<MatchContext> ctx;
  base::Ref<World> world;
};
CL_FIELDS(Rt, ctx, world);

/** A Program as it is bought: an id that is unique within the build, a display name, the proc coefficient, a tree. */
struct ProgramDef {
  std::string id;
  base::Opt<std::string> name = base::none;
  /**
   * Proc coefficient, 0 to 1: how strongly this Program's hits trigger the owner's on-hit Daemons. Deterministic:
   * every hit adds the coefficient to a counter and the Daemon fires each time the counter reaches 1, so 0.5
   * means "every second hit". Basic attacks count 1. Default 0.
   */
  base::Opt<double> proc = base::none;
  base::Json root;
};
CL_FIELDS(ProgramDef, id, name, proc, root);

/** A damage or healing amount: a flat part plus parts read from any of the 23 body stats, stacks, or distance. */
struct Amount {
  double flat;
  double weaponPower;
  double compute;
  double maxIntegrity;
  double plating;
  double firewall;
  double perStack;
  double perMetre;
  double fireRate;
  double attackRange;
  double projectileSpeed;
  double critChance;
  double lifesteal;
  double kineticPen;
  double techPen;
  double regen;
  double radius;
  double resilience;
  double healPower;
  double moveSpeed;
  double visionRange;
  double bandwidth;
  double bandwidthRegen;
  double energy;
  double energyRegen;
  double rechargeHaste;
};
CL_FIELDS(Amount, flat, weaponPower, compute, maxIntegrity, plating, firewall, perStack, perMetre, fireRate, attackRange, projectileSpeed, critChance,
          lifesteal, kineticPen, techPen, regen, radius, resilience, healPower, moveSpeed, visionRange, bandwidth, bandwidthRegen, energy,
          energyRegen, rechargeHaste);

CL_ENUM(ParamSpecTag, number, enum_, bool_, key, set, amount);

struct ParamSpecNumber {
  ParamSpecTag kind = ParamSpecTag::number;
  double min;
  double max;
  base::Opt<double> def = base::none;
  base::Opt<bool> integer = base::none;
  base::Opt<bool> optional = base::none;
  std::string unit;
  base::Opt<std::string> label = base::none;
  std::string doc;
};
CL_FIELDS(ParamSpecNumber, kind, min, max, def, integer, optional, unit, label, doc);
CL_TAG(ParamSpecNumber, kind);

struct ParamSpecEnum {
  ParamSpecTag kind = ParamSpecTag::enum_;
  base::Array<std::string> values;
  base::Opt<std::string> def = base::none;
  base::Opt<std::string> label = base::none;
  std::string doc;
};
CL_FIELDS(ParamSpecEnum, kind, values, def, label, doc);
CL_TAG(ParamSpecEnum, kind);

struct ParamSpecBool {
  ParamSpecTag kind = ParamSpecTag::bool_;
  bool def;
  base::Opt<std::string> label = base::none;
  std::string doc;
};
CL_FIELDS(ParamSpecBool, kind, def, label, doc);
CL_TAG(ParamSpecBool, kind);

struct ParamSpecKey {
  ParamSpecTag kind = ParamSpecTag::key;
  base::Opt<std::string> def = base::none;
  base::Opt<std::string> label = base::none;
  std::string doc;
};
CL_FIELDS(ParamSpecKey, kind, def, label, doc);
CL_TAG(ParamSpecKey, kind);

struct ParamSpecSet {
  ParamSpecTag kind = ParamSpecTag::set;
  base::Array<std::string> values;
  base::Opt<base::Array<std::string>> def = base::none;
  base::Opt<std::string> label = base::none;
  std::string doc;
};
CL_FIELDS(ParamSpecSet, kind, values, def, label, doc);
CL_TAG(ParamSpecSet, kind);

struct ParamSpecAmount {
  ParamSpecTag kind = ParamSpecTag::amount;
  double max;
  base::Opt<double> def = base::none;
  base::Opt<std::string> label = base::none;
  std::string doc;
};
CL_FIELDS(ParamSpecAmount, kind, max, def, label, doc);
CL_TAG(ParamSpecAmount, kind);

using ParamSpec = base::Union<ParamSpecNumber, ParamSpecEnum, ParamSpecBool, ParamSpecKey, ParamSpecSet, ParamSpecAmount>;

CL_ENUM(Category, root, charges, source, cost, recast, stage, hit, trigger, delivery, effect, action, condition);

CL_ENUM(SlotSpecTarget, unit, none, inherit);

struct SlotSpec {
  base::Array<Category> accepts;
  /** A list of nodes (true) or exactly one node (false). */
  bool many;
  base::Opt<bool> required = base::none;
  /** What the children can rely on: "unit" = each child runs with a unit as target; "none" = no unit; "inherit" = parent's target. */
  SlotSpecTarget target;
  base::Opt<std::string> label = base::none;
  std::string doc;
};
CL_FIELDS(SlotSpec, accepts, many, required, target, label, doc);

/** Where a block stands. Nothing is "done" without tests for its resolver and for its price term. */
CL_ENUM(BlockStatus, done, partial);

struct BlockSpec {
  std::string id;
  std::string axis;
  double tier;
  Category category;
  BlockStatus status;
  /** Plain-word player-facing display name (attached for every registered block in BLOCKS). */
  base::Opt<std::string> label = base::none;
  std::string summary;
  /** Structured player-facing counterplay guidance (attached for every registered block in BLOCKS). */
  base::Opt<std::string> counterplay = base::none;
  base::Opt<std::string> note = base::none;
  base::Opt<bool> hostile = base::none;
  base::Opt<bool> helpful = base::none;
  base::Record<ParamSpec> params;
  base::Record<base::Ref<SlotSpec>> slots;
  base::Opt<base::Fn<void(base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string message)> err)>> check = base::none;
  base::Opt<base::Fn<void(base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string message)> err)>> checkProgram =
      base::none;
  base::Opt<base::Fn<double(base::Ref<CNode> n, std::string slot, base::Array<base::Ref<CNode>> nodes)>> multiplicity = base::none;
  base::Opt<base::Fn<void(base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x)>> resolve = base::none;
  base::Opt<base::Fn<double(base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env)>> value = base::none;
  base::Opt<base::Fn<double(base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env)>> price = base::none;
  base::Opt<base::Fn<double(base::Ref<Pricer> pr, base::Ref<CNode> n, base::Opt<base::Ref<PriceEnv>> env)>> lock = base::none;
  base::Opt<base::Fn<double(base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env)>> hold = base::none;
  base::Opt<base::Fn<double(base::Ref<CNode> n)>> silences = base::none;
  base::Opt<base::Fn<double(base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<RechargeEvent> ev, base::Ref<ProgramState> ps)>> gain = base::none;
  base::Opt<base::Fn<double(base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<CompiledProgram> prog, double others)>> rate = base::none;
  base::Opt<bool> feedback = base::none;
  base::Opt<base::Fn<void(base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<Status> s, base::Ref<Entity> target)>> pulse = base::none;
  base::Opt<bool> sustainable = base::none;
  base::Opt<bool> keepsAim = base::none;
  base::Opt<bool> countsAsHit = base::none;
  base::Opt<bool> pve = base::none;
  base::Opt<AimKind> aim = base::none;
  base::Opt<bool> groundMobility = base::none;
  base::Opt<std::string> listens = base::none;
  base::Opt<ProgramKind> rootKind = base::none;
};
CL_FIELDS(BlockSpec, id, axis, tier, category, status, label, summary, counterplay, note, hostile, helpful, params, slots, check, checkProgram,
          multiplicity, resolve, value, price, lock, hold, silences, gain, rate, feedback, pulse, sustainable, keepsAim, countsAsHit, pve, aim,
          groundMobility, listens, rootKind);

/** One node of a validated Program. Parameters carry their defaults; children are indices into `nodes`. */
struct CNode {
  double idx;
  double parent;
  std::string slot;
  std::string block;
  base::Ref<BlockSpec> spec;
  base::Record<base::Json> p;
  /** Optional universal stat scaling coefficients on numeric parameters (`param -> { statKey -> coeff }`). */
  base::Opt<NodeScaleMap> scales = base::none;
  base::Record<base::Array<double>> kids;
  base::Array<std::string> chain;
  std::string path;
  bool hasUnit;
  bool atCast;
};
CL_FIELDS(CNode, idx, parent, slot, block, spec, p, scales, kids, chain, path, hasUnit, atCast);

CL_ENUM(ProgramKind, active, passive, channel, toggle);
CL_ENUM(AimKind, none, enemy, ally, point);

struct CastAim {
  AimKind kind;
  double range;
  /** Indices of cast-level targeted nodes whose `range` carries stat scaling (empty/undefined when unscaled). */
  base::Opt<base::Array<double>> rangeNodes = base::none;
  base::Array<std::string> classes;
  bool includeSelf;
  bool groundMobility;
  base::Opt<bool> anyMobility = base::none;
};
CL_FIELDS(CastAim, kind, range, rangeNodes, classes, includeSelf, groundMobility, anyMobility);

struct RuntimeCost {
  double integrity;
  double bandwidth;
  double energy;
  double credits;
};
CL_FIELDS(RuntimeCost, integrity, bandwidth, energy, credits);

inline constexpr double CC_SILENCE = 8;
inline constexpr double CC_VULNERABLE = 16;

struct CompiledProgram {
  std::string id;
  std::string name;
  double proc;
  base::Ref<ProgramDef> def;
  std::string key;
  double keyHash;
  base::Array<base::Ref<CNode>> nodes;
  ProgramKind kind;
  double maxCharges;
  base::Array<base::Ref<CNode>> sources;
  std::string chargeKey;
  std::string skeletonKey;
  base::Ref<RuntimeCost> cost;
  base::Ref<RuntimeCost> upkeep;
  double castSeconds;
  base::Array<base::Ref<CastAim>> aims;
  std::string group;
  base::Null<base::Ref<CNode>> recast;
  base::Null<base::Ref<CNode>> trigger;
  double expansion;
  base::Opt<bool> innate = base::none;
  base::Opt<bool> usableWhileDisabled = base::none;
  /** True when at least one node in `nodes` carries a non-empty `scales` map. */
  base::Opt<bool> hasScales = base::none;
  /** Precomputed count of body-stat scaling parts across `nodes` (for O(1) build budget checks). */
  base::Opt<double> scaleParts = base::none;
  /** True when at least one node can contribute Pass 1 standing or timed stat bonuses (`st.buff`, `mob.haste`, `frm.stance`, `st.steal`). */
  base::Opt<bool> hasPass1Stats = base::none;
};
CL_FIELDS(CompiledProgram, id, name, proc, def, key, keyHash, nodes, kind, maxCharges, sources, chargeKey, skeletonKey, cost, upkeep, castSeconds,
          aims, group, recast, trigger, expansion, innate, usableWhileDisabled, hasScales, scaleParts, hasPass1Stats);

}  // namespace cl::sim
