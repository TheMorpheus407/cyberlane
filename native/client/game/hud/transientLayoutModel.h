#pragma once

#include "base/base.h"

namespace cl::client {

CL_ENUM_DECLARED(TransientStack);
CL_ENUM_DECLARED(TransientItem);

base::Record<base::Record<base::Array<TransientItem>>, TransientStack> transientSlots();

CL_ENUM(TransientStack, upper, lower, feed, left, right);
CL_ENUM(TransientItem, threats, banner, relay, upperCues, firstCast, move, firstProgram, followLane, toast, lowerCues, captions, programTip, killFeed,
        leftCues, rightCues);
CL_ENUM(TransientSurface, match, modal, result);

base::Array<TransientStack> transientStacks();

base::Set<TransientItem> layoutTransients(base::Set<TransientItem> available, TransientSurface surface);

struct ScreenBounds {
  double left;
  double top;
  double right;
  double bottom;
};
CL_FIELDS(ScreenBounds, left, top, right, bottom);

bool clearOfTransients(base::Ref<ScreenBounds> label, base::Array<base::Ref<ScreenBounds>> stacks);

}  // namespace cl::client
