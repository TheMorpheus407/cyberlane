// State hashing. Two independent 32-bit FNV-1a style streams over the exact bit patterns of the numbers fed in,
// so that two worlds hash equal only if they are bit-identical in everything that was fed.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::sim {

class Hasher {
 public:
  virtual ~Hasher() = default;
  virtual void num(double v) = 0;
  virtual void int_(double v) = 0;
  virtual void bool_(bool v) = 0;
  virtual void str(std::string_view v) = 0;
  virtual std::string digest() = 0;
};

base::Ref<Hasher> createHasher();

}  // namespace cl::sim
