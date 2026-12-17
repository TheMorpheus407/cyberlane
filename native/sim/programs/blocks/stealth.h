// Wave 5 Stealth & Vision blocks: vis.stealth, vis.camouflage, vis.true_sight, wld.decoy, vis.disguise, vis.remote_view.
// All six enforce strict server-side fog filtering: hidden units produce zero information in enemy PlayerViews.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> visStealth();
base::Ref<BlockSpec> visCamouflage();
base::Ref<BlockSpec> visTrueSight();
base::Ref<BlockSpec> wldDecoy();
base::Ref<BlockSpec> visDisguise();
base::Ref<BlockSpec> visRemoteView();

}  // namespace cl::sim
