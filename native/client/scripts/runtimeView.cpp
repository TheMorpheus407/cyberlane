// RuntimeView, INSTRUCTION_LIMIT, SWITCHES, median (with RuntimeState, RuntimeStats) of packages/client/src/scripts/runtime.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
#include "client/scripts/runtimeView.h"

namespace cl::client {

base::Array<script::SwitchDomain> SWITCHES() {
  static thread_local const base::Array<script::SwitchDomain> value = {script::SwitchDomain::movement, script::SwitchDomain::attack,
                                                                       script::SwitchDomain::programs, script::SwitchDomain::shop};
  return value;
}

/** Median of a list of measurements; 0 for none. */
double median(base::Array<double> values) {
  if (values.length() == 0) return 0;
  const auto s = values.slice().sort([](double a, double b) { return a - b; });
  return s[base::floor(s.length() / 2)];
}

}  // namespace cl::client
