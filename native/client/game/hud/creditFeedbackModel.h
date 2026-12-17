#pragma once

#include <variant>

#include "base/base.h"
#include "client/game/point.h"
#include "protocol/messages.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"

namespace cl::client {

base::Map<sim::ViewEvent, base::Null<std::variant<double, base::Ref<Point>>>> creditSources(base::Ref<sim::PlayerView> view,
                                                                                            decltype(protocol::MatchStart::map) map);

}  // namespace cl::client
