// What the HUD shows of a Program, as visuals.ts makes it. Only the type, in a module without the bundler's icon
// list, so that HUD parts that run in Node tests (the action bar) can name it.
#pragma once

#include <string>

#include "base/base.h"
#include "client/programs/describe.h"
#include "client/programs/focus.h"
#include "client/programs/model.h"
#include "sim/pricing/stats.h"

namespace cl::client {

struct ProgramVisualIcon {
  IconSet set;
  double tile;
  std::string url;
  std::string filter;
};
CL_FIELDS(ProgramVisualIcon, set, tile, url, filter);

struct ProgramVisual {
  base::Ref<ProgramInfo> info;
  base::Ref<ProgramDescription> desc;
  base::Ref<ProgramVisualIcon> icon;
  /** The Program priced alone (regulation Operative, no Augments), or null if the price function refused it. */
  base::Null<base::Ref<sim::ProgramPrice>> alone;
};
CL_FIELDS(ProgramVisual, info, desc, icon, alone);

}  // namespace cl::client
