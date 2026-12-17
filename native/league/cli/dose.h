// The command `dose` of the league (packages/league/src/cli/dose.ts): its `main`, started by native/league/cli/main.cpp
// with the arguments after the command's name.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"

namespace cl::league {

base::Record<base::Json> dosePatch(base::Ref<sim::BalanceData> balance, std::string objective, double factor, bool alone);
base::Record<base::Json> offPatch();

/** Runs the command; the result is the exit code of the program. */
double doseMain(base::Array<std::string> argv);

}  // namespace cl::league
