// Types for the unified shop catalogue: data loaded from content/catalogue.json and pure step structures
// shared by the browser client, bots, and Lua scripts.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"

namespace cl::sim {

CL_ENUM(StatGroup, offence, defence, utility, resources);

CL_ENUM(CatalogueFamily, damage, control, protection, mobility, vision, summons, signature, conditions);

struct StatMeta {
  std::string label;
  std::string unit;
  StatGroup group;
  base::Opt<std::string> description = base::none;
  base::Opt<std::string> counterplay = base::none;
  base::Opt<std::string> tradeOff = base::none;
};
CL_FIELDS(StatMeta, label, unit, group, description, counterplay, tradeOff);

struct AmountStepMeta {
  double step;
  /** Optional smaller step for per-second amounts (dmg.dot). */
  base::Opt<double> dotStep = base::none;
  std::string label;
};
CL_FIELDS(AmountStepMeta, step, dotStep, label);

struct ParamStepRule {
  double step;
  /** True when a lower numeric value makes the Program stronger (e.g. recharge seconds, cast time, every-Nth). */
  base::Opt<bool> invert = base::none;
  /** True when `0` is a special maximum (e.g. 0 = Instant projectile or 0 = Indestructible object). */
  base::Opt<bool> zeroIsMax = base::none;
  /** True when `0` is the weakest state and smaller positive values are stronger (e.g. wld.trap.revealRange: 0 = Visible -> max -> ... -> min). */
  base::Opt<bool> zeroIsMin = base::none;
  /** Display label for `0` when `zeroIsMax` or `zeroIsMin` is true (e.g. "Instant", "Indestructible", "Visible"). */
  base::Opt<std::string> zeroLabel = base::none;
  std::string label;
};
CL_FIELDS(ParamStepRule, step, invert, zeroIsMax, zeroIsMin, zeroLabel, label);

struct PlainNode : base::Record<base::Json> {
  std::string block;
};
CL_FIELDS(PlainNode, block);

struct BlockAdditionRule {
  std::string id;
  std::string label;
  base::Array<std::string> slots;
  std::string value;
  base::Opt<bool> hostile = base::none;
  base::Opt<bool> helpful = base::none;
  base::Opt<CatalogueFamily> family = base::none;
  base::Opt<std::string> description = base::none;
  base::Opt<std::string> counterplay = base::none;
  base::Ref<PlainNode> node;
};
CL_FIELDS(BlockAdditionRule, id, label, slots, value, hostile, helpful, family, description, counterplay, node);

CL_ENUM(CatalogueProgramEntryKind, active, passive);

struct CatalogueProgramEntry {
  std::string id;
  std::string name;
  CatalogueProgramEntryKind kind;
  std::string summary;
  base::Opt<CatalogueFamily> family = base::none;
  base::Opt<std::string> description = base::none;
  base::Opt<std::string> counterplay = base::none;
  base::Ref<ProgramDef> def;
};
CL_FIELDS(CatalogueProgramEntry, id, name, kind, summary, family, description, counterplay, def);

struct CatalogueData {
  double version;
  base::Record<base::Ref<StatMeta>> stats;
  base::Record<base::Ref<AmountStepMeta>> amountSteps;
  base::Record<double> statParamSteps;
  double procStep;
  base::Record<base::Ref<ParamStepRule>> paramSteps;
  base::Array<base::Ref<BlockAdditionRule>> additions;
  base::Array<base::Ref<CatalogueProgramEntry>> programs;
};
CL_FIELDS(CatalogueData, version, stats, amountSteps, statParamSteps, procStep, paramSteps, additions, programs);

using AmountScaleKey = ScaleKey;

struct AmountTermView {
  AmountScaleKey key;
  std::string label;
  double coefficient;
  /** True for same-dimension stat ratios shown as percentages (e.g. Weapon power, Compute, Max integrity, Bandwidth). */
  bool ratio;
  /** Formatted term expression such as "50% Weapon power" or "2 per /s Fire rate". */
  base::Opt<std::string> unitText = base::none;
  double statValue;
  double contribution;
};
CL_FIELDS(AmountTermView, key, label, coefficient, ratio, unitText, statValue, contribution);

struct AmountBreakdown {
  double flat;
  base::Array<base::Ref<AmountTermView>> terms;
  /** Resolved total at the character's standing stats (flat + sum of stat scaling contributions). */
  double total;
  bool hasScaling;
  /** Plain readout such as "20 + 50% Weapon power = 45", or "20" when unscaled. */
  std::string text;
};
CL_FIELDS(AmountBreakdown, flat, terms, total, hasScaling, text);

struct ProgramAmountView {
  std::string path;
  std::string block;
  std::string param;
  base::Ref<AmountBreakdown> breakdown;
};
CL_FIELDS(ProgramAmountView, path, block, param, breakdown);

/** One stat scaling term on any valued parameter (Amount or scaled numeric parameter). */
struct ValueTermView {
  ScaleKey key;
  std::string label;
  double coefficient;
  /** Human-readable coefficient expression, e.g. "20% Weapon power", "0.05 s per m Attack range", "2 per /s Fire rate". */
  std::string unitText;
  double statValue;
  std::string statUnit;
  double contribution;
};
CL_FIELDS(ValueTermView, key, label, coefficient, unitText, statValue, statUnit, contribution);

/** Complete resolved readout for any valued parameter (Amount or scaled numeric parameter) at standing stats. */
struct ValueBreakdown {
  double base_;
  std::string unit;
  base::Array<base::Ref<ValueTermView>> terms;
  /** Unclamped sum (base + sum of standing stat contributions). */
  double unclamped;
  /** Clamped total within `[min, max]`. */
  double total;
  double max;
  /** True when `unclamped > max` and the natural bound clamps the live value. */
  bool capped;
  bool hasScaling;
  /** Plain readout such as "12/s + 2 per /s Fire rate + 0.5 per m Attack range = 17/s" or "3 s + 0.05 s per m Attack range = 3.3 s". */
  std::string text;
};
CL_FIELDS(ValueBreakdown, base_, unit, terms, unclamped, total, max, capped, hasScaling, text);

struct ProgramValueView {
  std::string path;
  std::string block;
  std::string param;
  std::string label;
  base::Ref<ValueBreakdown> breakdown;
};
CL_FIELDS(ProgramValueView, path, block, param, label, breakdown);

CL_ENUM(StepKind, stat, param, mode, scaling, proc, blockAdd, blockRemove, programAdd, programRemove, shape, activation, hitRule, sourceAdd,
        conditionWrap);

CL_ENUM(StepDirection, up, down);

CL_ENUM(CatalogueStepEntryKind, active, passive);

struct CatalogueStep {
  /** Stable identifier within the build (e.g. "stat:weapon:up", "prog:needle:root.do[0].onHit[0]:amount.compute:up"). */
  std::string id;
  StepKind kind;
  StepDirection direction;
  std::string label;
  /** Augment id for stats; Program id (or template id for programAdd) for Programs and Daemons. */
  std::string targetId;
  /** Tree path inside the Program ("root.do[0].onHit[0]"), or "" for stats and whole-Program steps. */
  std::string path;
  /** Parameter or amount-part key (e.g. "range", "amount.weaponPower"), or block id for additions/removals. */
  std::string field;
  /** Block id at `path`, or block id being added/removed; "" for stats and whole-Program steps. */
  std::string block;
  std::string before;
  std::string after;
  /** Full resolved scaling readout before/after for amount and scaled parameter steps (e.g. "3 s + 0.05 s per m Attack range = 3.3 s"). */
  base::Opt<std::string> resolvedBefore = base::none;
  base::Opt<std::string> resolvedAfter = base::none;
  /** Present on `scaling` steps: parameter key being scaled (e.g. "amount", "seconds", "pct", "radius"). */
  base::Opt<std::string> scalesParam = base::none;
  /** Present on `scaling` steps: stat or contextual key scaling the parameter (e.g. "fireRate", "attackRange", "lifesteal"). */
  base::Opt<ScaleKey> scaleStat = base::none;
  /** Credits needed when P(after) > P(before); 0 otherwise. */
  double cost;
  /** Credits refunded when P(after) < P(before), using rules.credits.sellRefund; 0 otherwise. */
  double refund;
  /** Whole-build price P(after) in Credits. */
  double price;
  /** Validated build ready to pass to `quote` or `commit`. */
  base::Ref<BuildRequest> build;
  /** Seconds remaining while this sell/downgrade step is locked after recent use, if sell-lock context was supplied. */
  base::Opt<double> lockedSeconds = base::none;
  /** Human-readable explanation when `lockedSeconds > 0` (e.g. "Locked for 38s after use"). */
  base::Opt<std::string> lockedReason = base::none;
  /** New Program definition (with unique id) for `programAdd`. */
  base::Opt<base::Ref<ProgramDef>> program = base::none;
  base::Opt<CatalogueStepEntryKind> entryKind = base::none;
  base::Opt<std::string> entrySummary = base::none;
  base::Opt<CatalogueFamily> entryFamily = base::none;
  base::Opt<std::string> entryDescription = base::none;
  base::Opt<std::string> entryCounterplay = base::none;
};
CL_FIELDS(CatalogueStep, id, kind, direction, label, targetId, path, field, block, before, after, resolvedBefore, resolvedAfter, scalesParam,
          scaleStat, cost, refund, price, build, lockedSeconds, lockedReason, program, entryKind, entrySummary, entryFamily, entryDescription,
          entryCounterplay);

/** Optional live-match state passed to `buildCatalogue` / `programCatalogue` / `findStep` so sell/downgrade steps reflect post-use locks. */
struct CatalogueOptions {
  /** Remaining post-use sell-lock seconds (> 0) per equipped Program id. */
  base::Opt<base::Record<double>> sellLockSeconds = base::none;
  /** Remaining post-use sell-lock seconds (> 0) per Augment id locked by a recently used dependent Program. */
  base::Opt<base::Record<double>> sellLockAugmentSeconds = base::none;
};
CL_FIELDS(CatalogueOptions, sellLockSeconds, sellLockAugmentSeconds);

struct StatEntry {
  std::string id;
  AugmentStat stat;
  std::string label;
  std::string unit;
  StatGroup group;
  base::Opt<std::string> description = base::none;
  base::Opt<std::string> counterplay = base::none;
  base::Opt<std::string> tradeOff = base::none;
  double level;
  /** The stat's reference level (the range the balance was measured on). No cap: levels go on beyond it. */
  double maxLevel;
  double value;
  double perLevel;
  base::Null<base::Ref<CatalogueStep>> up;
  base::Null<base::Ref<CatalogueStep>> down;
};
CL_FIELDS(StatEntry, id, stat, label, unit, group, description, counterplay, tradeOff, level, maxLevel, value, perLevel, up, down);

struct ProgramCatalogue {
  std::string id;
  std::string name;
  ProgramKind kind;
  double price;
  base::Array<base::Ref<ProgramAmountView>> amounts;
  /** Resolved value breakdowns for every valued parameter (amounts and scalable numeric parameters) in this Program. */
  base::Array<base::Ref<ProgramValueView>> values;
  base::Array<base::Ref<CatalogueStep>> steps;
  base::Null<base::Ref<CatalogueStep>> remove;
  /** Seconds remaining on this Program's post-use sell lock when lock context was supplied (0 or omitted when unlocked). */
  base::Opt<double> sellLockSeconds = base::none;
};
CL_FIELDS(ProgramCatalogue, id, name, kind, price, amounts, values, steps, remove, sellLockSeconds);

struct BuildCatalogue {
  double price;
  base::Ref<Standing> standing;
  base::Array<base::Ref<StatEntry>> stats;
  base::Array<base::Ref<ProgramCatalogue>> programs;
  base::Array<base::Ref<CatalogueStep>> additions;
  base::Array<base::Ref<CatalogueStep>> steps;
};
CL_FIELDS(BuildCatalogue, price, standing, stats, programs, additions, steps);

}  // namespace cl::sim
