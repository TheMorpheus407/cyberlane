// Bot interface, the default bots, and the builds of the league's comparison.
#include "bots/index.h"

namespace cl::bots {

base::Record<BotFactory> BOT_TYPES() {
  static thread_local const base::Record<BotFactory> value = {
      {"laner", createLaner},
      {"jungler", createJungler},
      {"denier", createDenier},
  };
  return value;
}

/** A bot by type: a default bot, or one of the builds (`BUILD_NAMES`). */
base::Ref<Bot> createBot(std::string type, base::Ref<BotInit> init) {
  const auto defaultFactory = BOT_TYPES().get(type);
  const auto factory = defaultFactory.has() ? *defaultFactory : BUILD_BOTS().get(type).orElse(BotFactory{});
  if (!factory) {
    const auto known = BOT_TYPES().keys().concat(BUILD_BOTS().keys());
    throw base::Error(base::cat("unknown bot type \"", type, "\" (known: ", known.join(", "), ")"));
  }
  return factory(init);
}

}  // namespace cl::bots
