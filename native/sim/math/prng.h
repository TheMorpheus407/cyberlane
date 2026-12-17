// Seeded generator (mulberry32). The rules use no randomness; this exists for bots and for cosmetic choices
// outside the rules, so that those are reproducible from the match seed too.
#pragma once

#include "base/base.h"

namespace cl::sim {

class Prng {
 public:
  virtual ~Prng() = default;
  /** Uniform in [0, 1). */
  virtual double next() = 0;
  /** Uniform integer in [0, n). */
  virtual double int_(double n) = 0;
};

base::Ref<Prng> createPrng(double seed);

}  // namespace cl::sim
