#include "client/game/contactIntegrity.h"

namespace cl::client {

// Snapshots bracket up to a command window of hits. Use the previous bar until
// each contact tick, then reconcile regeneration and rounding with the next snapshot.
double contactIntegrity(double start, double end, double target, base::Array<sim::ViewEvent> events, double tick) {
  double value = start;
  bool changed = false;
  bool pending = false;
  for (const auto& event : events) {
    const auto eventDamage = event.tryAs<sim::ViewEventDamage>();
    const auto eventHeal = event.tryAs<sim::ViewEventHeal>();
    if ((!eventDamage && !eventHeal) || (eventDamage ? eventDamage->target : eventHeal->target) != target) continue;
    if (CL_GET(event, tick) > tick) {
      pending = true;
      continue;
    }
    value += eventHeal ? eventHeal->amount : -eventDamage->amount;
    changed = true;
  }
  return changed && !pending ? end : base::max(0, value);
}

double meterLoss(double before, double after, double amount) {
  const double displayed = base::ceil(before) - base::ceil(after);
  // Overkill, healing and simultaneous sources can make the bar delta differ from this receipt.
  return displayed > 0 && base::abs(displayed - amount) < 1 ? displayed : amount;
}

}  // namespace cl::client
