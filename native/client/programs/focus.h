// Which block a Program's icon stands for, and which tile and tint show it. The focus is the block that carries
// most of the Program's price: the most expensive effect or action, else its delivery, else the root. The tile
// for the focus comes from content/program-icons.json, which can pick a different tile by context (the delivery
// that carries the block, its hit rule, a parameter). Pure functions of the compiled Program and, optionally, its
// price breakdown; no DOM, so the same code runs in the browser, in tests and in tools.
#pragma once

#include <string>
#include <variant>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/pricing/stats.h"
#include "sim/programs/types.h"

namespace cl::client {

CL_ENUM(IconSet, attack, control, utility);

using ParamValue = std::variant<std::string, double, bool>;

struct ParamTestRange {
  base::Opt<double> min = base::none;
  base::Opt<double> max = base::none;
};
CL_FIELDS(ParamTestRange, min, max);

/** A value, a list of allowed values, or a numeric range (both ends included). */
using ParamTest = std::variant<std::string, double, bool, base::Array<ParamValue>, base::Ref<ParamTestRange>>;

/** One context rule of the icon mapping; every condition that is given must hold. See the JSON file's comment. */
struct IconRule {
  std::string tile;
  base::Opt<base::Array<std::string>> via = base::none;
  base::Opt<base::Record<ParamTest>> viaParams = base::none;
  base::Opt<bool> viaAtCast = base::none;
  base::Opt<base::Array<std::string>> hit = base::none;
  base::Opt<base::Array<std::string>> within = base::none;
  base::Opt<base::Array<std::string>> contains = base::none;
  base::Opt<base::Record<ParamTest>> params = base::none;
  base::Opt<bool> atCast = base::none;
  base::Opt<base::Record<ParamTest>> rootParams = base::none;
};
CL_FIELDS(IconRule, tile, via, viaParams, viaAtCast, hit, within, contains, params, atCast, rootParams);

struct BlockIcon {
  std::string tile;
  base::Opt<base::Array<base::Ref<IconRule>>> rules = base::none;
};
CL_FIELDS(BlockIcon, tile, rules);

CL_ENUM(ProgramIconDataTints, kinetic, tech, override_, neutral);

struct ProgramIconData {
  base::Record<base::Array<std::string>, IconSet> sets;
  /** Accent colour the tiles are drawn in. */
  std::string base_;
  base::Record<std::string, ProgramIconDataTints> tints;
  std::string fallback;
  /** Ancestors skipped when looking for the block that carries a node (timers, conditions, recast stages). */
  base::Array<std::string> transparent;
  base::Array<base::Ref<IconRule>> overrides;
  base::Record<base::Ref<BlockIcon>> blocks;
};
CL_FIELDS(ProgramIconData, sets, base_, tints, fallback, transparent, overrides, blocks);

base::Ref<ProgramIconData> PROGRAM_ICONS();
base::Array<IconSet> ICON_SETS();
/** Block categories that can be the focus of a Program; every block of these needs an entry in the mapping. */
base::Array<std::string> FOCUS_CATEGORIES();

struct TileRef {
  IconSet set;
  double tile;
};
CL_FIELDS(TileRef, set, tile);

struct ProgramIcon : TileRef {
  base::Ref<sim::CNode> focus;
  base::Null<sim::DamageType> damageType;
};
CL_FIELDS_EXTENDS(ProgramIcon, TileRef, focus, damageType);

/** "attack/02" -> { set: "attack", tile: 2 }. Throws on anything that does not name one of the 48 tiles. */
base::Ref<TileRef> parseTile(std::string ref);

/** Ancestors of a node, nearest first, the root last. */
base::Array<base::Ref<sim::CNode>> ancestorsOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);

/** Every node below `n`, in tree order. */
base::Array<base::Ref<sim::CNode>> descendantsOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);

/** The nearest ancestor that is not a timer, condition or recast stage: the delivery, trigger or root carrying `n`. */
base::Null<base::Ref<sim::CNode>> carrierOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);

/** True if a damage block hurts the owner by choice (inside del.self): a drawback, not damage the Program deals. */
bool selfInflicted(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);

/** Credits of a Program's breakdown summed by tree path (a block can have several lines: value, waves, synergies). */
base::Record<double> creditsByPath(base::Opt<base::Ref<sim::ProgramPrice>> price = base::none);

/**
 * The block a Program is about: the most expensive effect or action (credits of all breakdown lines at its path;
 * ties go to the first in tree order). Without a priced effect (no price given, or nothing above zero), the first
 * delivery in tree order, where del.self and del.delay count only if there is no other; otherwise the root.
 */
base::Ref<sim::CNode> programFocus(base::Ref<sim::CompiledProgram> prog, base::Opt<base::Ref<sim::ProgramPrice>> price = base::none);

/**
 * The damage type of a Program: the type of its most expensive damage block, else of its first damage block in
 * tree order; null if it deals no damage. Damage the owner deals to itself (inside del.self) does not count.
 */
base::Null<sim::DamageType> programDamageType(base::Ref<sim::CompiledProgram> prog, base::Opt<base::Ref<sim::ProgramPrice>> price = base::none);

/** The tile for one node of a Program: overrides, then the block's rules, then its default, then the fallback. */
base::Ref<TileRef> iconTile(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);

/** Icon of a Program: the tile of its focus block and the damage type that tints it. */
base::Ref<ProgramIcon> programIcon(base::Ref<sim::CompiledProgram> prog, base::Opt<base::Ref<sim::ProgramPrice>> price = base::none);

/** Tint colour for a damage type ("neutral" for Programs without damage), or null if the mapping gives none. */
base::Null<std::string> tintColour(base::Null<sim::DamageType> damageType);

}  // namespace cl::client
