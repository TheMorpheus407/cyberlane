// Seeded generator (mulberry32). The rules use no randomness; this exists for bots and for cosmetic choices
// outside the rules, so that those are reproducible from the match seed too.
#include "sim/math/prng.h"

namespace cl::sim {

namespace {

class CreatePrngObject : public Prng {
 public:
  explicit CreatePrngObject(double seed) : a(base::ushr(seed, 0)) {}

  double next() override {
    a = base::ushr(a + 0x6d2b79f5, 0);
    double t = a;
    t = base::imul(base::bitXor(t, base::ushr(t, 15)), base::bitOr(t, 1));
    t = base::bitXor(t, t + base::imul(base::bitXor(t, base::ushr(t, 7)), base::bitOr(t, 61)));
    return base::ushr(base::bitXor(t, base::ushr(t, 14)), 0) / 4294967296;
  }

  double int_(double n) override { return base::floor(next() * n); }

 private:
  double a;
};

}  // namespace

base::Ref<Prng> createPrng(double seed) {
  return base::create<CreatePrngObject>(seed);
}

}  // namespace cl::sim
