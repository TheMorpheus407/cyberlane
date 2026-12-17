// The hash the rules core takes of its state (packages/sim/src/math/hash.ts), bit for bit: two independent 32-bit
// streams over the exact bit patterns of what is fed in. A match replayed here must give the digests the TypeScript
// game recorded, tick by tick; that comparison is the oracle of the port.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace cl::base {

class StateHash {
 public:
  /** A number by its 64 bits, low word first. -0 counts as 0. */
  void num(double value) noexcept;
  /** A number as the 32-bit integer `value | 0`. */
  void int32(double value) noexcept;
  /** A boolean as the word 1 or 0. */
  void boolean(bool value) noexcept;
  /** A string as its length and its UTF-16 code units. */
  void str(std::string_view value) noexcept;
  /** Sixteen hexadecimal digits: both streams, the first one first. */
  [[nodiscard]] std::string digest() const;

 private:
  void word(std::uint32_t w) noexcept;

  std::uint32_t h1_ = 0x811c9dc5U;
  std::uint32_t h2_ = 0x01000193U;
};

}  // namespace cl::base
