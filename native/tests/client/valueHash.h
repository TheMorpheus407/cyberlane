// The oracle's value hash over a JSON value of native/base: how a part of a frame is compared with the tape
// without storing it. The same function as valueHash in port/oracle/lib/hash.ts: a value is hashed as JSON would
// carry it (an undefined member does not exist, a number that is not finite is null, -0 is 0), keys in the order
// of their UTF-16 code units, so that the order in which a program inserted them plays no part.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

/** 16 hex digits over a JSON value. */
std::string valueHash(base::Json value);

/** The first place where two JSON values differ, as a path like `self.programs[2].id` with both values; empty if they are equal. */
std::string firstDifference(base::Json expected, base::Json actual, std::string path = "");

}  // namespace cl::client
