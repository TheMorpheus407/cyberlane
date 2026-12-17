#include "client/world/random.h"

namespace cl::client {

/** Deterministic pseudo-random numbers (mulberry32), so a map always looks the same. */
base::Fn<double()> seededRandom(double seed) {
  const base::Cell<double> a(base::ushr(seed, 0));
  return [=]() {
    a.set(base::ushr(a.get() + 0x6d2b79f5, 0));
    double t = a.get();
    t = base::imul(base::bitXor(t, base::ushr(t, 15)), base::bitOr(t, 1));
    t = base::bitXor(t, t + base::imul(base::bitXor(t, base::ushr(t, 7)), base::bitOr(t, 61)));
    return base::ushr(base::bitXor(t, base::ushr(t, 14)), 0) / 4294967296;
  };
}

}  // namespace cl::client
