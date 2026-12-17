// Minimal command line parsing: --name value pairs and bare flags.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::league {

struct Args {
  base::Record<std::string> options;
  base::Array<std::string> positional;
};
CL_FIELDS(Args, options, positional);

base::Ref<Args> parseArgs(base::Array<std::string> argv);

double intOption(base::Ref<Args> args, std::string name, double fallback);

/** "1-10", "3", or "1,4,9" to a list of seeds. */
base::Array<double> seedList(std::string spec);

}  // namespace cl::league
