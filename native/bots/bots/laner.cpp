// Laner: walks its lane, last-hits, fights, attacks structures behind its Drones, goes home when low, buys Augments.
#include "bots/bots/laner.h"

#include "bots/brain.h"
#include "bots/home.h"
#include "bots/lane.h"
#include "bots/objectives.h"

namespace cl::bots {

namespace {

class CreateLanerObject : public Bot {
 public:
  explicit CreateLanerObject(base::Ref<BotInit> init) : brain(createBrain(init, false)) {}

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

base::Ref<Bot> createLaner(base::Ref<BotInit> init) {
  return base::create<CreateLanerObject>(init);
}

}  // namespace cl::bots
