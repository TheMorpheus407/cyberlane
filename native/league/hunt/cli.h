// The command `hunt` of the league (packages/league/src/hunt/cli.ts): its `main`, started by native/league/cli/main.cpp
// with the arguments after the command's name.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::league {

/** Runs the hunt; the result is the exit code of the program (0 clean, 1 breaches found). */
double huntMain(base::Array<std::string> argv);

}  // namespace cl::league
