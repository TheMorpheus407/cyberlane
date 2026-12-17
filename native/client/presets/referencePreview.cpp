// The shop a build order is made and checked against outside a match: the shipped content with the human
// command window. A match charges its own prices; an order carries none.
#include "client/presets/referencePreview.h"

#include "sim/content/data.h"
#include "sim/context.h"
#include "sim/pricing/preview.h"

namespace cl::client {

static base::Ref<sim::BalanceData> balance();

static base::Ref<sim::BalanceData> balance() {
  static thread_local const auto value = base::fromJson<base::Ref<sim::BalanceData>>(base::readJsonFile(base::contentPath("balance.json")));
  return value;
}

constexpr double REFERENCE_WINDOW_TICKS = 8;
constexpr double REFERENCE_TEAM_SIZE = 4;

base::Ref<sim::BalanceData> REFERENCE_BALANCE() {
  static thread_local const auto value = balance();
  return value;
}

base::Ref<sim::Preview> referencePreview() {
  return sim::createPreview(REFERENCE_BALANCE(), sim::DEFAULT_PRICING(), REFERENCE_WINDOW_TICKS, REFERENCE_TEAM_SIZE);
}

}  // namespace cl::client
