#pragma once

#include "base/base.h"
#include "client/world/fields.h"

namespace cl::client {

/** A storefront can hide a figure several metres before its feet reach the curb. */
bool foregroundBank(base::Ref<Field> walk, double x, double z, double eyeX, double eyeZ, double reach);

}  // namespace cl::client
