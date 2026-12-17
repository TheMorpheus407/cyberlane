// A bot that plays one of the builds: it shops by the build's opening, plays its lane like the Laner, casts its
// Programs and, if the build says so, dodges. Casting follows the generic tactic (tactic.ts), which reads the
// definitions; a build with `tactic: "kit"` uses its hand-written kit instead (kit.ts), kept for comparison.
#include "bots/bots/builder.h"

#include "bots/brain.h"
#include "bots/dodge.h"
#include "bots/home.h"
#include "bots/kit.h"
#include "bots/lane.h"
#include "bots/objectives.h"
#include "bots/tactic.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

namespace {

class CreateBuildBotObject : public Bot {
 public:
  CreateBuildBotObject(base::Ref<BuildSpec> spec, base::Ref<BotInit> init) : spec(spec), brain(createBrain(init, false, spec->opening, spec->plans)) {
    // The build's own way home, or the Uplink every Operative holds where that switch is on.
    uplink = spec->uplink.has() ? spec->uplink : brain->uplink;
    brain->uplink = uplink;
    tactic = createTacticState(uplink);
    byKit = spec->tactic == BuildSpecTactic::kit;
  }

  base::Array<sim::Command> onWindow(base::Ref<sim::PlayerView> view) override {
    if (view->winner != base::none) return {};
    track(brain, view);
    auto field = homeLogic(brain, view);
    if (!field.has()) field = objectiveField(brain, view, Role::lane);
    auto commands = field.has() ? *field : laneField(brain, view);
    // A channel of its own choosing: the bot stands still for it unless it has to leave.
    const auto casting = view->self->casting;
    if (casting != base::none && casting->kind == sim::CastingViewKind::channel && casting->program != uplink && brain->mode == BrainMode::field) {
      commands = commands.filter([&](sim::Command c) { return CL_GET(c, type) == sim::CommandTag::commit; });
      brain->lastKey = "";
    }
    if (spec->dodge) {
      const auto step = dodgeCommand(brain, view);
      if (step != base::none) {
        // Stepping out comes first: it replaces whatever the bot wanted to do with its feet and its weapon.
        // The lane logic forgets what it last sent, so that it sends its order again once the danger is over.
        brain->lastKey = "";
        const base::Array<sim::Command> out = {};
        for (const auto& c : commands) {
          if (CL_GET(c, type) == sim::CommandTag::commit) out.push(c);
        }
        out.push(*step);
        return out;
      }
    }
    const auto cast = byKit ? castCommand(brain, view, spec->kit) : tacticCommand(brain, view, tactic);
    if (cast != base::none) brain->lastKey = "";
    return withCast(commands, cast);
  }

 private:
  base::Ref<BuildSpec> spec;
  base::Ref<Brain> brain;
  base::Null<std::string> uplink;
  base::Ref<TacticState> tactic;
  bool byKit;
};

}  // namespace

BotFactory createBuildBot(base::Ref<BuildSpec> spec) {
  return [=](base::Ref<BotInit> init) -> base::Ref<Bot> {
    return base::create<CreateBuildBotObject>(spec, init);
  };
}

namespace {

class CreateDodgeOnlyObject : public Bot {
 public:
  explicit CreateDodgeOnlyObject(base::Ref<BotInit> init) : brain(createBrain(init, false)) {
    // The reference model itself: it leaves whatever it can, without asking what staying would cost.
    brain->dodgeAll = true;
  }

  base::Array<sim::Command> onWindow(base::Ref<sim::PlayerView> view) override {
    if (view->winner != base::none) return {};
    const auto step = dodgeCommand(brain, view);
    return step == base::none ? base::Array<sim::Command>{} : base::Array<sim::Command>{*step};
  }

 private:
  base::Ref<Brain> brain;
};

}  // namespace

/**
 * A bot that does nothing but step out of what it sees coming. It is the dodging target of the reference model
 * on its own, without a lane to play: tests and tools use it to measure what can be dodged.
 */
base::Ref<Bot> createDodgeOnly(base::Ref<BotInit> init) {
  return base::create<CreateDodgeOnlyObject>(init);
}

base::Record<BotFactory> BUILD_BOTS() {
  static thread_local const base::Record<BotFactory> value = [] {
    const base::Record<BotFactory> result = {};
    for (const auto& name : BUILDS().keys()) {
      result.set(name, createBuildBot(BUILDS()[name]));
      if (BUILDS()[name]->kit.length() > 0) {
        const auto copy = base::make<BuildSpec>(*BUILDS()[name]);
        copy->tactic = BuildSpecTactic::kit;
        result.set(name + ".kit", createBuildBot(copy));
      }
    }
    return result;
  }();
  return value;
}

}  // namespace cl::bots
