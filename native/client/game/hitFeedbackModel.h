#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

CL_ENUM(HitPriority, ambient, observed, personal, danger);
CL_ENUM(Delivery, line, area, target);

HitPriority hitPriority(double self, base::Null<double> source, double target, bool operative);

CL_ENUM(HealAttributionResultPriority, personal, observed);
struct HealAttributionResult {
  base::Null<double> source;
  HealAttributionResultPriority priority;
};
CL_FIELDS(HealAttributionResult, source, priority);

base::Ref<HealAttributionResult> healAttribution(double self, double target, base::Opt<double> source = base::none);

Delivery deliveryOf(base::Opt<std::string> shape, bool program);

struct HitScaleResult {
  bool heavy;
  HitPriority priority;
  double size;
  double alpha;
  double life;
  double flash;
  double displacement;
  double hold;
};
CL_FIELDS(HitScaleResult, heavy, priority, size, alpha, life, flash, displacement, hold);

base::Ref<HitScaleResult> hitScale(double amount, double maxIntegrity, HitPriority priority, bool reduced, bool critical = false);
using HitScale = HitScaleResult;

// Reserve capacity for the player even if all nearby waves land on the same frame.
class SecondaryContacts {
 private:
  base::Array<double> ends = {};

 public:
  bool admit(double now, base::Ref<HitScale> hit);
};

}  // namespace cl::client
