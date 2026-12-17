#include "client/game/hitFeedbackModel.h"

namespace cl::client {

HitPriority hitPriority(double self, base::Null<double> source, double target, bool operative) {
  if (target == self) return HitPriority::danger;
  if (source == self) return HitPriority::personal;
  return operative ? HitPriority::observed : HitPriority::ambient;
}

base::Ref<HealAttributionResult> healAttribution(double self, double target, base::Opt<double> source) {
  return base::make<HealAttributionResult>({
      .source = source,
      .priority = target == self || source == self ? HealAttributionResultPriority::personal : HealAttributionResultPriority::observed,
  });
}

Delivery deliveryOf(base::Opt<std::string> shape, bool program) {
  if (shape == "circle" || shape == "nova" || shape == "cone") return Delivery::area;
  if (shape == "line" || shape == "move" || !program) return Delivery::line;
  return Delivery::target;
}

base::Ref<HitScaleResult> hitScale(double amount, double maxIntegrity, HitPriority priority, bool reduced, bool critical) {
  const double fraction = base::min(1, base::max(0, amount) / base::max(1, maxIntegrity));
  const double strength = base::sqrt(base::min(1, fraction / 0.30));
  const double attention = base::Record<double, HitPriority>{
      {HitPriority::ambient, 0.40},
      {HitPriority::observed, 0.73},
      {HitPriority::personal, 1},
      {HitPriority::danger, 1},
  }[priority];
  const bool heavy = critical || fraction >= 0.15;
  return base::make<HitScaleResult>({
      .heavy = heavy,
      .priority = priority,
      .size = (0.54 + 0.84 * strength) * attention,
      .alpha = attention,
      .life = heavy ? 0.29 : 0.12 + 0.09 * strength,
      .flash = (0.30 + 0.42 * strength) * attention * (reduced ? 0.45 : 1),
      .displacement = reduced ? 0 : (0.045 + 0.135 * strength) * attention,
      .hold = heavy && !reduced && (priority == HitPriority::personal || priority == HitPriority::danger) ? 0.05 : 0,
  });
}

// Reserve capacity for the player even if all nearby waves land on the same frame.
bool SecondaryContacts::admit(double now, base::Ref<HitScale> hit) {
  if (hit->priority == HitPriority::personal || hit->priority == HitPriority::danger) return true;
  ends = ends.filter([&](double end) { return end > now; });
  if (ends.length() >= (hit->priority == HitPriority::ambient ? 5 : 8)) return false;
  ends.push(now + hit->life);
  return true;
}

}  // namespace cl::client
