// The eleven example scripts as ways to play: a kit of Programs and a tactic that stay, and a purchase order that
// is free. A player rewrites the order of a script when prices change; the league does the same
// (meta/orders.ts), and this file is what both sides of that agree on.
//
// An order names Programs by their id in the script's kit. The kits live in Lua (content/scripts/bot-*/kit.lua)
// and are read from there through the script host, so that there is one source for every definition.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "sim/programs/types.h"

namespace cl::league {

struct OrderStepAugment {
  std::string augment;
};
CL_FIELDS(OrderStepAugment, augment);

struct OrderStepProgram {
  std::string program;
};
CL_FIELDS(OrderStepProgram, program);

struct OrderStepReplace {
  std::string replace;
  std::string program;
  double at;
};
CL_FIELDS(OrderStepReplace, replace, program, at);

/** One purchase of an order: an Augment level, a Program of the kit, or a swap of one Program for another. */
using OrderStep = base::Union<OrderStepAugment, OrderStepProgram, OrderStepReplace>;

struct Order {
  base::Array<OrderStep> opening;
  /** Augments bought round and round after the opening. */
  base::Array<std::string> cycle;
};
CL_FIELDS(Order, opening, cycle);

/** Orders by team size ("1", "4") and script name. This is content/scripts/orders.json. */
struct OrderFile {
  std::string note;
  /** Fingerprint of the prices each team size's orders were made for. */
  base::Record<std::string> madeFor;
  base::Record<base::Record<base::Ref<Order>>> orders;
};
CL_FIELDS(OrderFile, note, madeFor, orders);

base::Array<std::string> PLAYSTYLES();

/**
 * Scripts whose style is a restriction on what they buy: the Augments their order may contain. The carry buys
 * for its weapon only (a Program-less carry of Weapon Power and Fire Rate is a legitimate style).
 */
base::Record<base::Array<std::string>> AUGMENTS_OF();

/**
 * The orders the scripts were written with, as data: what the hand-written `opening` of each main.lua buys.
 * Conditions of the hand-written orders are flattened (a swap "once build and purse are worth 7000" stays; a
 * choice at the counter becomes the order it usually takes). The optimiser starts from these.
 */
base::Record<base::Ref<Order>> HAND_ORDERS();

using Kits = base::Record<base::Record<base::Ref<sim::ProgramDef>>>;

/** The Programs of every example script, by script and Program id, read from the Lua kits. */
Kits loadKits();

/** Checks an order against a kit: every Program it names exists, a swap replaces what an earlier step bought. */
base::Array<std::string> orderProblems(base::Ref<Order> order, base::Record<base::Ref<sim::ProgramDef>> kit, base::Array<std::string> augments);

/**
 * An order as a build a bot can play: the TypeScript tactic (`ts:<name>`), the generic script (`gen:<name>`) or
 * the script the order belongs to (`ord:<script>:<name>`). The Uplink is bought second, as the hand-written
 * orders do; where every Operative has one from the start that step is done before the match begins.
 */
base::Ref<bots::BuildSpec> specOf(std::string name, base::Ref<Order> order, base::Record<base::Ref<sim::ProgramDef>> kit);

/**
 * The steps of an order as a bot buys them: an order with Programs buys the Uplink second, as the hand-written
 * orders do. Where every Operative holds an Uplink from the start that step is done before the match begins;
 * where it has to be bought, an order of Augments alone goes without, as the two scripts without Programs do.
 */
base::Array<OrderStep> withUplink(base::Array<OrderStep> opening);

std::string ORDER_FILE();

base::Ref<OrderFile> readOrderFile(std::string file = ORDER_FILE());

/** The order a script plays with in a team of this size: the optimised one if there is one, else the hand-written one. */
base::Ref<Order> orderFor(base::Ref<OrderFile> file, double teamSize, std::string name);

/** content/scripts/common/orders.lua: the same orders as a Lua module the scripts read. */
std::string ordersLua(base::Ref<OrderFile> file);

}  // namespace cl::league
