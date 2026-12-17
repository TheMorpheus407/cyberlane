// Shared by the tests of native/base: the values Node computed (vectors/vectors.json, see vectors/README.md) and the
// helpers to compare doubles by their bits.
#pragma once

#include <bit>
#include <cstdint>
#include <string>

#include "base/test.h"

namespace cl::basetest {

namespace base = cl::base;

/** A file of the vectors folder, by its path inside that folder. */
inline std::string vectorsPath(const std::string& path) {
  std::string here = __FILE__;
  here.resize(here.rfind('/'));
  return here + "/vectors/" + path;
}

/** The whole vector file, read once per test program. */
inline const base::Json& vectors() {
  static const base::Json all = base::readJsonFile(vectorsPath("vectors.json"));
  return all;
}

/** A double from the sixteen hex digits of its bits. */
inline double fromBits(const base::Json& text) {
  const std::string& digits = text.asString();
  const auto high = static_cast<std::uint64_t>(base::parseInt(digits.substr(0, 8), 16));
  const auto low = static_cast<std::uint64_t>(base::parseInt(digits.substr(8), 16));
  return std::bit_cast<double>((high << 32U) | low);
}

/** The sixteen hex digits of a double's bits; every NaN shows as the one NaN JavaScript has. */
inline std::string bitsOf(double value) {
  const std::uint64_t bits = value != value ? 0x7ff8000000000000ULL : std::bit_cast<std::uint64_t>(value);
  return base::padStart(base::toString(static_cast<double>(bits >> 32U), 16), 8, "0") +
         base::padStart(base::toString(static_cast<double>(bits & 0xffffffffULL), 16), 8, "0");
}

/** The bits Node recorded for a result, shown the same way (which NaN an operation gives is the processor's choice). */
inline std::string expectedBits(const base::Json& text) {
  return bitsOf(fromBits(text));
}

/** The generator of the rules core (native/sim/math/prng.h), for the tests that need Node's pseudo-random choices again. */
class Mulberry {
 public:
  explicit Mulberry(double seed) : a_(base::toUint32(seed)) {}
  double next() {
    a_ += 0x6d2b79f5U;
    std::uint32_t t = a_;
    t = (t ^ (t >> 15U)) * (t | 1U);
    t ^= t + (t ^ (t >> 7U)) * (t | 61U);
    return static_cast<double>(t ^ (t >> 14U)) / 4294967296.0;
  }
  double integer(double n) { return base::floor(next() * n); }

 private:
  std::uint32_t a_;
};

}  // namespace cl::basetest
