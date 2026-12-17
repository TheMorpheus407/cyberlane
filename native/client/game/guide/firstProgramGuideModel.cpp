#include "client/game/guide/firstProgramGuideModel.h"

namespace cl::client {

FirstProgramGuideState firstProgramGuideState(FirstProgramGuideState state, base::Ref<Shopper> self) {
  return state == FirstProgramGuideState::finished || !self->inBase || self->build->programs.length() > 0 ? FirstProgramGuideState::finished
                                                                                                          : FirstProgramGuideState::available;
}

}  // namespace cl::client
