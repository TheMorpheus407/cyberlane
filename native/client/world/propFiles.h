#pragma once

#include <string>

#include "base/base.h"
#include "client/game/render/quality.h"

namespace cl::client {

/** A street prop's files from the coarsest to the one its setting ends on (art/world/gen/furniture/<prop>-<tier>.glb). */
base::Array<std::string> propFiles(std::string prop, WorldQuality quality);

}  // namespace cl::client
