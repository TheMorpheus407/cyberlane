#pragma once

#include <string>
#include <variant>

#include "base/base.h"

namespace cl::client {

struct HudMessage {
  std::variant<std::string, base::Fn<auto()->std::string>> text;
  double until;
  double priority;
};
CL_FIELDS(HudMessage, text, until, priority);

base::Ref<HudMessage> showMessage(base::Null<base::Ref<HudMessage>> current, decltype(HudMessage::text) text, double now, double duration = 1500,
                                  double priority = 0);

std::string visibleMessage(base::Null<base::Ref<HudMessage>> message, double now);

}  // namespace cl::client
