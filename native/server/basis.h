// What all matches of one mode on one map have in common and none of them changes. Building it takes many times longer
// than a tick, and all matches of a server run in one thread: the server builds it once, before it is needed
// (ContentCatalog), so that a match that starts does not make the running ones wait.
#pragma once

#include "base/base.h"
#include "league/content.h"
#include "sim/content/data.h"
#include "sim/context.h"
#include "sim/pricing/preview.h"

namespace cl::server {

/** All of it is immutable: matches share the objects, one after the other and side by side. */
struct MatchBasis {
  base::Ref<league::MatchContent> content;
  base::Ref<sim::MatchContext> ctx;
  /** The public content as the bots get it: a copy apart from the one the rules work with, one for all bots. */
  base::Ref<sim::MapData> map;
  base::Ref<sim::BalanceData> balance;
  base::Ref<sim::ModeData> mode;
  base::Ref<sim::PricingData> pricing;
  /** The bots' price preview over that copy. */
  base::Ref<sim::Preview> preview;
};

base::Ref<MatchBasis> createMatchBasis(base::Ref<league::MatchContent> content);

}  // namespace cl::server
