#include "client/game/guide/firstCastGuideModel.h"
#include "client/game/hud/actionBarModel.h"

namespace cl::client {

base::Null<base::Ref<FirstCastGuideModel>> firstCastGuideModel(bool completed, base::Null<double> previewSlot,
                                                               base::Fn<std::string(Action action)> label) {
  if (completed || previewSlot == base::none) return base::none;
  return base::make<FirstCastGuideModel>({
      .column = base::mod(*previewSlot, SLOTS_PER_LAYER),
      // Releasing the Program key casts even if Shift is still held.
      .key = base::RegExp(R"(^Shift\+)").replace(label(programAction(*previewSlot)), ""),
  });
}

}  // namespace cl::client
