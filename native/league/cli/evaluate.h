// The command `evaluate` of the league (packages/league/src/cli/evaluate.ts): its `main`, started by native/league/cli/main.cpp
// with the arguments after the command's name.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::league {

/** Runs the command; the result is the exit code of the program. */
double evaluateMain(base::Array<std::string> argv);

}  // namespace cl::league
