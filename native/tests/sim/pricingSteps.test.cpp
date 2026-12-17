#include "base/test.h"
#include "sim/pricing/preview.h"
#include "sim/shop/index.h"
#include "tests/sim/helpers.h"

#include <cmath>
#include <map>
#include <string>

namespace cl::sim {
namespace {

using Programs = base::Array<base::Ref<ProgramDef>>;

struct StepPair {
  base::Ref<CatalogueStep> up;
  base::Ref<CatalogueStep> down;
};

double netCost(const base::Ref<CatalogueStep>& step) {
  return step->cost - step->refund;
}

CL_TEST("Shop parameter upgrades never cost less than the corresponding downgrades") {
  const auto preview = createPreview(loadBalance(), DEFAULT_PRICING(), 3);
  std::map<std::string, base::Ref<ProgramDef>> catalogue;
  for (const auto& entry : DEFAULT_CATALOGUE()->programs) catalogue.emplace(entry->id, entry->def);

  std::string inversions;
  for (const auto& [id, program] : catalogue) {
    for (const std::string context : {"alone", "overclock", "refresh", "six"}) {
      Programs programs{program};
      if (context == "six") {
        for (const std::string other : {"overclock", "refresh", "chargedarc", "needle", "brush", "contact"}) {
          if (other != id && programs.length() < 6) programs.push(catalogue.at(other));
        }
        test::equal(programs.length(), 6);
      } else if (context != "alone") {
        auto partner = base::make<ProgramDef>(*catalogue.at(context));
        if (context == id) partner->id += "2";
        programs.push(partner);
      }

      const auto build = base::make<BuildRequest>({.augments = {}, .programs = programs});
      const auto shop = preview->programCatalogue(build, id);
      const auto label = id + " (" + context + ")";
      test::ok(shop.has(), label + " missing from shop");
      std::map<std::string, StepPair> pairs;
      for (const auto& step : (*shop)->steps) {
        if (step->kind != StepKind::param) continue;
        const auto key = step->path + ":" + step->field;
        test::ok(std::isfinite(netCost(step)) && step->cost >= 0 && step->refund >= 0, label + " " + step->id);
        auto& pair = pairs[key];
        auto& side = step->direction == StepDirection::up ? pair.up : pair.down;
        test::ok(!side, label + " duplicate " + step->id);
        side = step;
      }
      test::ok(!pairs.empty(), label + " has no parameter steps");
      for (const auto& [key, pair] : pairs) {
        // At a parameter limit the shop offers only one direction.
        if (!pair.up || !pair.down) continue;
        if (netCost(pair.up) < netCost(pair.down)) {
          inversions += base::cat("\n", label, " ", key, " from ", pair.up->before, " to ", pair.up->after, " costs ", netCost(pair.up), ", to ",
                                  pair.down->after, " costs ", netCost(pair.down));
        }
      }
    }
  }
  test::ok(inversions.empty(), "Cheaper upgrades:" + inversions);
}

CL_TEST("Holo Brush with Overclock costs at least as much at 20 s recharge as at 24 s from 22 s") {
  const auto preview = createPreview(loadBalance(), DEFAULT_PRICING(), 3);
  Programs programs;
  for (const auto& entry : DEFAULT_CATALOGUE()->programs) {
    if (entry->id == "brush" || entry->id == "overclock") programs.push(entry->def);
  }
  test::equal(programs.length(), 2);
  const auto build = base::toJson(BuildRequest{.augments = {}, .programs = programs}).deepClone();
  const int brush = programs[0]->id == "brush" ? 0 : 1;
  const auto recharge = build["programs"][brush]["root"]["charges"]["sources"][0];
  test::equal(recharge["seconds"].asNumber(), 22);
  const auto price = [&](double seconds) {
    recharge.asObject().set("seconds", seconds);
    const double credits = preview->price(build);
    test::ok(credits >= 0, base::cat("Invalid build at ", seconds, " s"));
    return credits;
  };
  const double start = price(22);
  const double faster = price(20) - start;
  const double slower = price(24) - start;
  test::ok(faster >= slower, base::cat("22 to 20 costs ", faster, ", 22 to 24 costs ", slower));
}

}  // namespace
}  // namespace cl::sim
