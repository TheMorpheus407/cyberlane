// The oracle's word hasher: the two 32-bit streams of packages/sim/src/math/hash.ts, written again here so that the
// oracle does not use the hasher of the core it checks. The toy core hashes its state with it; json.cpp hashes
// values with it.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace cl::oracle {

class WordHasher {
 public:
  /** With `tap`, every word fed is also appended there: the trace a divergence is explained from. */
  explicit WordHasher(std::vector<uint32_t>* tap = nullptr) : tap_(tap) {}

  void word(uint32_t w) {
    if (tap_ != nullptr) tap_->push_back(w);
    h1_ = (h1_ ^ w) * 0x01000193u;
    h2_ = ((h2_ ^ w) + 0x9e3779b9u) * 0x85ebca6bu;
    h2_ ^= h2_ >> 15;
  }

  /** A double by its bits, low word first; -0 as 0. */
  void num(double v) {
    const double n = v == 0 ? 0 : v;
    uint64_t bits = 0;
    std::memcpy(&bits, &n, sizeof bits);
    word(static_cast<uint32_t>(bits));
    word(static_cast<uint32_t>(bits >> 32));
  }

  /** What JavaScript's `v | 0` gives for an integer that fits a double: the low 32 bits. */
  void integer(int64_t v) { word(static_cast<uint32_t>(static_cast<uint64_t>(v))); }

  void boolean(bool v) { word(v ? 1 : 0); }

  /** Length and UTF-16 code units. */
  void str(const std::u16string& s) {
    word(static_cast<uint32_t>(s.size()));
    for (const char16_t c : s) word(c);
  }

  std::string digest() const {
    static const char* digits = "0123456789abcdef";
    std::string out(16, '0');
    for (int i = 0; i < 8; i++) {
      out[static_cast<size_t>(i)] = digits[(h1_ >> (28 - 4 * i)) & 15];
      out[static_cast<size_t>(8 + i)] = digits[(h2_ >> (28 - 4 * i)) & 15];
    }
    return out;
  }

 private:
  std::vector<uint32_t>* tap_;
  uint32_t h1_ = 0x811c9dc5u;
  uint32_t h2_ = 0x01000193u;
};

}  // namespace cl::oracle
