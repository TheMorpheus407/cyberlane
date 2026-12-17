// Calibration benchmark panel: measures all 8 reference builds + legitimate archetypes + remediated
// outliers + interference/scaling builds against the full 8-reference field on Backstreet 1v1.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"

namespace cl::league {

struct CalibrationPanelEntry {
  std::string group;
  std::string name;
  base::Ref<bots::BuildSpec> build;
};
CL_FIELDS(CalibrationPanelEntry, group, name, build);

base::Array<base::Ref<CalibrationPanelEntry>> CALIBRATION_PANEL();

/** The command `hunt-calibrate` (the file's `main`, guide 4a): the result is the exit code of the program. */
double huntCalibrateMain(base::Array<std::string> argv);

}  // namespace cl::league
