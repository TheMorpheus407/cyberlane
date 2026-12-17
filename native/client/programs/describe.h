// Plain-language descriptions of Programs for tooltips, the shop catalog and the build editor: one summary
// sentence, the tree as nested lines, key figures, the damage type, what a cast aims at, and whether the Program
// takes its owner home. Every registered block has one small text template; parameters are read from the
// compiled Program (defaults filled in), numbers keep at most two decimals, and no block id reaches the text.
// Pure: no DOM, so tests and tools use it as the browser does.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/pricing/stats.h"
#include "sim/programs/types.h"

namespace cl::client {

CL_ENUM(ProgramDescriptionKind, active, passive, channel, toggle);

struct ProgramDescriptionLines {
  double depth;
  std::string text;
};
CL_FIELDS(ProgramDescriptionLines, depth, text);

struct ProgramDescriptionFacts {
  std::string label;
  std::string value;
};
CL_FIELDS(ProgramDescriptionFacts, label, value);

CL_ENUM(ProgramDescriptionAim, none, enemy, ally, point);

struct ProgramDescription {
  std::string name;
  ProgramDescriptionKind kind;
  /** One plain sentence: what it does, e.g. "Fires a skillshot that deals Tech damage and slows." */
  std::string summary;
  /** What happens, nested by depth, generated from the tree. */
  base::Array<base::Ref<ProgramDescriptionLines>> lines;
  /** Key figures for tooltips and the shop catalog (Range, Damage, Charges, Recharge, Cost, Wind-up, ...). */
  base::Array<base::Ref<ProgramDescriptionFacts>> facts;
  base::Null<sim::DamageType> damageType;
  /** What a cast must supply (from prog.aims[0].kind). */
  ProgramDescriptionAim aim;
  /** True if the Program takes its owner home (mob.teleport to the base): the client puts it on the Uplink key too. */
  bool recall;
};
CL_FIELDS(ProgramDescription, name, kind, summary, lines, facts, damageType, aim, recall);

/** A number with at most two decimals, trailing zeros dropped. Never "NaN". */
std::string fmt(double v);

/** "70 (+0.6 x Compute, +0.12 x Weapon Power)"; without a flat part "1.3 x Weapon Power"; nothing at all "0". */
std::string amountText(base::Ref<sim::Amount> a);

/** What one recharge source needs per charge: "5 s", "3 hits on enemy Drones", "1 takedown". */
std::string sourceText(base::Ref<sim::CNode> n);

/** "1 charge, recharges every 5 s", "3 charges, one more after 3 hits on enemy Drones"; "" without charges. */
std::string chargesSentence(base::Ref<sim::CompiledProgram> prog);

/**
 * Describes a compiled Program. With its price breakdown the damage type follows the most expensive damage block
 * (as the icon tint does); without one it is the type of the first damage block.
 */
base::Ref<ProgramDescription> describeProgram(base::Ref<sim::CompiledProgram> prog, base::Opt<base::Ref<sim::ProgramPrice>> price = base::none);

}  // namespace cl::client
