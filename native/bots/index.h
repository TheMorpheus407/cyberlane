// Bot interface, the default bots, and the builds of the league's comparison.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/analyse.h"
#include "bots/api.h"
#include "bots/bots/builder.h"
#include "bots/bots/denier.h"
#include "bots/bots/jungler.h"
#include "bots/bots/laner.h"
#include "bots/builds.h"
#include "bots/dodge.h"
#include "bots/geometry.h"
#include "bots/kit.h"
#include "bots/shop.h"
#include "bots/tactic.h"

namespace cl::bots {

/** The default bots of the modes (M1): they buy Augments only. */
base::Record<BotFactory> BOT_TYPES();

/** A bot by type: a default bot, or one of the builds (`BUILD_NAMES`). */
base::Ref<Bot> createBot(std::string type, base::Ref<BotInit> init);

}  // namespace cl::bots
