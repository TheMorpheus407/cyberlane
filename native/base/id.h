// A typed id for new code at the boundaries (native/client and the Unreal modules): a whole number that cannot be
// mixed up with an id of another kind. Translated code does not use it: there an id stays the `number` or `string`
// the TypeScript has, so that the translation is one to one.
//
//   struct EntityTag;
//   using EntityId = base::Id<EntityTag>;
#pragma once

#include <compare>
#include <cstddef>
#include <functional>

namespace cl::base {

template <class Tag>
class Id {
 public:
  constexpr Id() noexcept = default;
  /** From the number the rules core uses; 0 is "none" there and here. */
  constexpr explicit Id(double value) noexcept : value_(value) {}

  [[nodiscard]] constexpr double value() const noexcept { return value_; }
  [[nodiscard]] constexpr bool valid() const noexcept { return value_ != 0; }
  friend constexpr auto operator<=>(Id a, Id b) noexcept = default;

 private:
  double value_ = 0;
};

}  // namespace cl::base

template <class Tag>
struct std::hash<cl::base::Id<Tag>> {
  std::size_t operator()(cl::base::Id<Tag> id) const noexcept { return std::hash<double>()(id.value()); }
};
