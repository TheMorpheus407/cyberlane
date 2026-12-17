// SHA-256 over bytes, synchronous and without platform APIs, so that locking a script package gives the same
// hash in Node, in a browser and in a worker. Written from the standard (FIPS 180-4).
#pragma once

#include <string>

#include "base/base.h"

namespace cl::script {

/** SHA-256 of `data` as 64 lower-case hex digits. */
std::string sha256Hex(base::Uint8Array data);

}  // namespace cl::script
