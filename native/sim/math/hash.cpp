// State hashing. Two independent 32-bit FNV-1a style streams over the exact bit patterns of the numbers fed in,
// so that two worlds hash equal only if they are bit-identical in everything that was fed.
//
// The TypeScript reads the bits of a number through two typed arrays over one buffer and mixes them with Math.imul.
// That mixing is base::StateHash (native/base/hash.h), written once and tested against Node; this file gives it the
// interface of the TypeScript.
#include "sim/math/hash.h"

namespace cl::sim {

namespace {

class CreateHasherObject : public Hasher {
 public:
  void num(double v) override {
    // Normalise -0 to 0; both behave identically in the rules.
    hash.num(v);
  }
  void int_(double v) override { hash.int32(v); }
  void bool_(bool v) override { hash.boolean(v); }
  void str(std::string_view v) override { hash.str(v); }
  std::string digest() override { return hash.digest(); }

 private:
  base::StateHash hash;
};

}  // namespace

base::Ref<Hasher> createHasher() {
  return base::create<CreateHasherObject>();
}

}  // namespace cl::sim
