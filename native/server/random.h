// Randomness of the operating system for what must not be guessed (session tokens) and for what a server picks
// freely (room codes, match seeds): node:crypto's randomBytes and randomInt. Never used by the rules.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::server {

/** `randomBytes(n).toString("base64url")`. */
std::string randomToken(double bytes);

/** `randomInt(min, max)`: a whole number from min (inclusive) to max (exclusive), uniformly. */
double randomInt(double min, double max);

}  // namespace cl::server
