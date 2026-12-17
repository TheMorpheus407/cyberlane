// Denier: plays like the Laner and additionally finishes its own low Drones (attack with allowOwn), so that the
// enemy receives only the reduced share for them.
#include "bots/bots/denier.h"

#include "bots/brain.h"
#include "bots/home.h"
#include "bots/lane.h"
#include "bots/objectives.h"

namespace cl::bots {

namespace {

class CreateDenierObject : public Bot {
 public:
  explicit CreateDenierObject(base::Ref<BotInit> init) : brain(createBrain(init, true)) {}

  base::Array<sim::Command> onWindow(base::Ref<sim::PlayerView> view) override {
    if (view->winner != base::none) return base::Array<sim::Command>{};
    const auto home = homeLogic(brain, view);
    if (home.has()) return *home;
    const auto objective = objectiveField(brain, view, Role::lane);
    return objective.has() ? *objective : laneField(brain, view);
  }

 private:
  const base::Ref<Brain> brain;
};

}  // namespace

base::Ref<Bot> createDenier(base::Ref<BotInit> init) {
  return base::create<CreateDenierObject>(init);
}

}  // namespace cl::bots
