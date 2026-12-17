#include "client/game/hud/actionBarModel.h"

#include <tuple>
#include "client/game/hud/formatModel.h"

namespace cl::client {

static base::Ref<SlotModelResult> slotModel(std::string key, base::Null<base::Ref<ProgramVisual>> visual,
                                            base::Opt<base::Ref<sim::ProgramStateView>> state, base::Ref<SlotStatus> status, bool aiming, bool flash);

namespace {
struct LocksValue {
  std::string short_;
  std::string text;
};
CL_FIELDS(LocksValue, short_, text);
}  // namespace

static base::Record<base::Ref<LocksValue>, SlotLockValue> locks() {
  static thread_local const base::Record<base::Ref<LocksValue>, SlotLockValue> value = {
      {SlotLockValue::noCharge, base::make<LocksValue>({.short_ = "", .text = "No charge"})},
      {SlotLockValue::noBandwidth, base::make<LocksValue>({.short_ = "BW", .text = "Not enough Bandwidth"})},
      {SlotLockValue::noEnergy, base::make<LocksValue>({.short_ = "EN", .text = "Not enough Energy"})},
      {SlotLockValue::noIntegrity, base::make<LocksValue>({.short_ = "HP", .text = "Not enough Integrity"})},
      {SlotLockValue::noCredits, base::make<LocksValue>({.short_ = "CR", .text = "Not enough Credits"})},
      {SlotLockValue::disabled, base::make<LocksValue>({.short_ = "LOCK", .text = "Casting disabled"})},
      {SlotLockValue::outOfRange, base::make<LocksValue>({.short_ = "RANGE", .text = "Out of range"})},
      {SlotLockValue::busy, base::make<LocksValue>({.short_ = "", .text = "Already casting"})},
  };
  return value;
}

Action programAction(double slot) {
  return base::cat("program", slot + 1);
}

base::Array<base::Null<std::string>> assignSlots(base::Array<base::Null<std::string>> previous, base::Array<std::string> active) {
  const auto next = previous.map([&](base::Null<std::string> id) { return id.has() && active.includes(*id) ? id : base::none; });
  for (const auto& id : active) {
    const double free = next.indexOf(base::none);
    if (free == -1) break;
    if (!next.includes(id)) next.set(free, id);
  }
  return next;
}

static base::Ref<SlotModelResult> slotModel(std::string key, base::Null<base::Ref<ProgramVisual>> visual,
                                            base::Opt<base::Ref<sim::ProgramStateView>> state, base::Ref<SlotStatus> status, bool aiming,
                                            bool flash) {
  if (!visual || !state) return base::make<SlotModelResult>({.key = key, .program = base::none});
  const double charges = status->charges.orElse(state->charges);
  const base::Null<double> recharge =
      charges < state->maxCharges ? base::Null<double>(charges < state->charges ? 0 : fraction(state->fill, 1)) : base::none;
  const auto cost = visual->info->cost;
  const double bandwidth = cost->bandwidth;
  const double energy = cost->energy;
  const double integrity = cost->integrity;
  const double credits = cost->credits;
  const auto costs = base::Array<std::tuple<double, std::string>>{{bandwidth, "BW"}, {energy, "EN"}, {integrity, "HP"}, {credits, "CR"}}.flatMap(
      [](std::tuple<double, std::string> entry) {
        const auto [value, unit] = entry;
        return value > 0 ? base::Array<std::string>{base::cat(base::round(value), " ", unit)} : base::Array<std::string>{};
      });
  const auto stage = status->stage.orElse(base::none);
  return base::make<SlotModelResult>({
      .key = key,
      .program = base::make<SlotModelResultProgram>({
          .visual = *visual,
          .recharge = recharge,
          .aiming = aiming,
          .flash = flash,
          .on = state->on,
          .lock = status->lock,
          .lockText = status->lock.has() ? locks()[*status->lock]->short_ : "",
          .hint = status->chargeWait.orElse(base::none)
                      ? (*status->chargeWait)->message
                      : (status->lock.has() ? base::cat(visual->info->name, " · ", locks()[*status->lock]->text) : visual->info->name),
          .chargeTime = status->chargeWait.orElse(base::none) ? (*status->chargeWait)->label : "",
          .charges = !status->chargeWait.orElse(base::none) && (state->maxCharges > 1 || charges == 0) ? base::str(charges) : "",
          .cost = costs.join(" · "),
          .costLabel = costs.length() > 1 ? base::cat(costs[0], " +") : costs.get(0).orElse(""),
          .stage = stage ? base::Null<base::Ref<SlotModelResultProgramStage>>(base::make<SlotModelResultProgramStage>(
                               {.label = base::cat(stage->next, "/", stage->of, " ", base::toFixed(stage->left, 1), "s"),
                                .fill = fraction(stage->left, stage->total)}))
                         : base::none,
      }),
  });
}

base::Ref<ActionBarModelResult> actionBarModel(base::Ref<sim::SelfView> self, base::Array<base::Null<std::string>> slots,
                                               base::Null<base::Ref<sim::ProgramDef>> uplink, double layer,
                                               base::Fn<std::string(Action action)> labels, base::Ref<VisualSource> visuals,
                                               base::Fn<base::Ref<SlotStatus>(std::string id)> status, double aiming, base::Array<double> flashes,
                                               double now, double hover) {
  const base::Map<std::string, base::Null<base::Ref<ProgramVisual>>> defs;
  self->build->programs.forEach([&](base::Ref<sim::ProgramDef> def) { defs.set(def->id, visuals->of(def)); });
  const base::Map<std::string, base::Ref<sim::ProgramStateView>> states;
  self->programs.forEach([&](base::Ref<sim::ProgramStateView> state) { states.set(state->id, state); });
  for (const auto& state : self->programs) {
    if (state->borrowed.orElse(base::none)) {
      defs.set(state->id, visuals->of(**state->borrowed));
    }
  }
  const auto drawSlot = [&](double slot, base::Null<std::string> id, base::Null<base::Ref<ProgramVisual>> visual, std::string label) {
    const auto state = id.has() && !id->empty() ? states.get(*id) : base::none;
    const auto slotStatus = id.has() && !id->empty() && visual && states.has(*id) ? status(*id) : base::make<SlotStatus>({.lock = base::none});
    return slotModel(label, visual, state, slotStatus, aiming == slot, now < flashes.get(slot).orElse(base::NaN));
  };
  const auto visible = slots.slice(layer * SLOTS_PER_LAYER, (layer + 1) * SLOTS_PER_LAYER).map([&](base::Null<std::string> id, double index) {
    const double slot = layer * SLOTS_PER_LAYER + index;
    const auto visual = id.has() && !id->empty() ? defs.get(*id).orElse(base::none) : base::none;
    return drawSlot(slot, id, visual, labels(programAction(slot)));
  });
  base::Null<base::Ref<SlotModelResult>> innate = base::none;
  if (uplink) {
    const auto visual = visuals->of(*uplink);
    innate = drawSlot(PROGRAM_SLOTS, uplink->id, visual, labels("uplink"));
  }
  const auto tip = hover == SLOTS_PER_LAYER ? (innate ? innate->program : base::none) : (visible.get(hover) ? visible[hover]->program : base::none);
  return base::make<ActionBarModelResult>({
      .visible = visible,
      .innate = innate,
      .layer = layer == 1                                                                               ? "Shift layer"
               : slots.slice(SLOTS_PER_LAYER).some([](base::Null<std::string> id) { return id.has(); }) ? "Hold Shift for more"
                                                                                                        : "",
      .shifted = layer == 1,
      .passives = defs.values()
                      .toArray()
                      .filter([](base::Null<base::Ref<ProgramVisual>> visual) { return visual && visual->info->kind == sim::ProgramKind::passive; })
                      .map([](base::Null<base::Ref<ProgramVisual>> visual) { return *visual; }),
      .tooltip = tip ? base::Null<base::Ref<ActionBarModelResultTooltip>>(
                           base::make<ActionBarModelResultTooltip>({.visual = tip->visual, .innate = hover == SLOTS_PER_LAYER}))
                     : base::none,
  });
}

std::string overclockModel(base::Null<double> seconds, base::Ref<OverclockModelBoost> boost) {
  return seconds == base::none ? ""
                               : base::cat("OVERCLOCK · Regen ×", base::toNumber(base::toFixed(1 + boost->regen, 2)), " · Recharge +",
                                           base::round(boost->recharge * 100), "% · ", base::ceil(*seconds), "s");
}

}  // namespace cl::client
