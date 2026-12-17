#include "client/game/hud/transientLayoutModel.h"

namespace cl::client {

base::Record<base::Record<base::Array<TransientItem>>, TransientStack> transientSlots() {
  static thread_local const base::Record<base::Record<base::Array<TransientItem>>, TransientStack> value = {
      {TransientStack::upper,
       {
           {"safety", {TransientItem::threats}},
           {"objective", {TransientItem::banner, TransientItem::relay}},
           {"warning", {TransientItem::upperCues}},
       }},
      {TransientStack::lower,
       {
           {"instruction", {TransientItem::firstCast, TransientItem::move, TransientItem::firstProgram, TransientItem::followLane}},
           {"feedback", {TransientItem::toast, TransientItem::lowerCues}},
           {"speech", {TransientItem::captions}},
           {"details", {TransientItem::programTip}},
       }},
      {TransientStack::feed, {{"takedowns", {TransientItem::killFeed}}}},
      {TransientStack::left, {{"warning", {TransientItem::leftCues}}}},
      {TransientStack::right, {{"warning", {TransientItem::rightCues}}}},
  };
  return value;
}

namespace {

using SlotGroup = decltype(transientSlots())::Value;
template <typename T>
using Values = typename T::Value;

}  // namespace

base::Array<TransientStack> transientStacks() {
  static thread_local const base::Array<TransientStack> value = transientSlots().keys();
  return value;
}

base::Set<TransientItem> layoutTransients(base::Set<TransientItem> available, TransientSurface surface) {
  if (surface == TransientSurface::modal) return base::Set<TransientItem>{};
  if (surface == TransientSurface::result)
    return base::Set<TransientItem>::from(available.has(TransientItem::captions) ? base::Array<TransientItem>{TransientItem::captions}
                                                                                 : base::Array<TransientItem>{});

  const base::Set<TransientItem> visible;
  for (const auto& stack : transientStacks()) {
    for (const auto& [name, slot] : transientSlots()[stack].entries()) {
      if (name == "feedback") {
        // Side by side leaves the playing field clear even at larger caption scales.
        for (const auto& item : slot)
          if (available.has(item)) visible.add(item);
        continue;
      }
      // Each slot yields to its first available item. The other sources retain their own lifetimes.
      const auto item = slot.find([&](TransientItem candidate) { return available.has(candidate); });
      if (item.has() && *item == TransientItem::programTip && (visible.has(TransientItem::captions) || visible.has(TransientItem::firstCast)))
        continue;
      if (item.has()) visible.add(*item);
    }
  }
  return visible;
}

bool clearOfTransients(base::Ref<ScreenBounds> label, base::Array<base::Ref<ScreenBounds>> stacks) {
  return stacks.every([&](base::Ref<ScreenBounds> stack) {
    return stack->right <= label->left || stack->left >= label->right || stack->bottom <= label->top || stack->top >= label->bottom;
  });
}

}  // namespace cl::client
