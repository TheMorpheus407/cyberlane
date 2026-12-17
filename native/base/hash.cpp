#include "base/hash.h"

#include <bit>

#include "base/number.h"
#include "base/string.h"

namespace cl::base {

// The TypeScript computes in 32-bit integers through Math.imul, `^` and `>>>`; unsigned arithmetic gives the same
// bits. `(h2 ^ w) + 0x9e3779b9` is a sum of doubles there, which Math.imul then wraps into 32 bits: the same as
// wrapping addition.
void StateHash::word(std::uint32_t w) noexcept {
  h1_ = (h1_ ^ w) * 0x01000193U;
  h2_ = ((h2_ ^ w) + 0x9e3779b9U) * 0x85ebca6bU;
  h2_ ^= h2_ >> 15U;
}

void StateHash::num(double value) noexcept {
  // The bits as they are, as the TypeScript reads them through a Float64Array. That includes the sign of a NaN (the
  // processor's own, from 0/0 or sqrt(-1), has it set; the literal has not), which V8 does not normalise either.
  const std::uint64_t bits = std::bit_cast<std::uint64_t>(value == 0 ? 0.0 : value);
  word(static_cast<std::uint32_t>(bits));
  word(static_cast<std::uint32_t>(bits >> 32U));
}

void StateHash::int32(double value) noexcept {
  word(toUint32(value));
}

void StateHash::boolean(bool value) noexcept {
  word(value ? 1U : 0U);
}

void StateHash::str(std::string_view value) noexcept {
  bool ascii = true;
  for (const char c : value) ascii = ascii && static_cast<unsigned char>(c) < 0x80;
  if (ascii) {
    word(static_cast<std::uint32_t>(value.size()));
    for (const char c : value) word(static_cast<unsigned char>(c));
    return;
  }
  const std::u16string units = toUtf16(value);
  word(static_cast<std::uint32_t>(units.size()));
  for (const char16_t unit : units) word(unit);
}

std::string StateHash::digest() const {
  return padStart(toString(h1_, 16), 8, "0") + padStart(toString(h2_, 16), 8, "0");
}

}  // namespace cl::base
