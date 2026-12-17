// The seam's typed intents (client/view/intents.h) as the JSON records the client's logic takes.
#pragma once

#include "base/base.h"
#include "client/view/intents.h"

namespace cl::client {

/** A seam intent as the record the client's logic takes: `type` is the struct's name in intents.h, every field under its own name. */
base::Json intentJson(const view::Intent& intent);

}  // namespace cl::client
