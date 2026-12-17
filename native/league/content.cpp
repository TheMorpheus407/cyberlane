// Loads maps, balance and modes from content/. The only file access the match runner needs besides its output.
#include "league/content.h"

#include "base/host.h"
#include "league/host.h"
#include "sim/content/data.h"
#include "sim/content/rules.h"
#include "sim/math/hash.h"

namespace cl::league {

static std::string fingerprint(std::string text);

std::string CONTENT_DIR() {
  static thread_local const std::string value = dirname(base::contentPath("x"));
  return value;
}

static std::string fingerprint(std::string text) {
  const auto h = sim::createHasher();
  h->str(text);
  return h->digest();
}

base::Ref<MatchContent> loadContent(std::string mapId, std::string modeId, std::string dir) {
  if (!base::RegExp("^[a-z0-9-]+$").test(mapId)) throw base::Error(base::cat("invalid map id \"", mapId, "\""));
  const std::string mapText = base::readTextFile(joinPath(dir, "maps", base::cat(mapId, ".json")));
  const std::string balanceText = base::readTextFile(joinPath(dir, "balance.json"));
  const std::string pricingText = base::readTextFile(joinPath(dir, "pricing.json"));
  const auto modes = base::Json::parse(base::readTextFile(joinPath(dir, "modes.json")));
  const auto mode = modes[modeId];
  if (!mode.truthy()) throw base::Error(base::cat("unknown mode \"", modeId, "\" (known: ", modes.asObject().keys().join(", "), ")"));
  if (!mode["maps"].asArray().includes(mapId)) {
    throw base::Error(base::cat("mode ", modeId, " is not played on ", mapId, " (maps: ", mode["maps"].asArray().join(", "), ")"));
  }
  // Measuring a rule variant or a coefficient without editing the content files: CYBERLANE_BALANCE is a JSON
  // patch laid over balance.json (unknown keys are refused), CYBERLANE_PRICING a JSON object of coefficient
  // values. Both reach every process and worker of a run through the environment, and both are part of the
  // fingerprints, so a journal or a replay never mixes runs with different rules.
  const std::string balancePatch = getEnv("CYBERLANE_BALANCE").orElse("");
  const std::string pricingPatch = getEnv("CYBERLANE_PRICING").orElse("");
  auto balance = base::parse<base::Ref<sim::BalanceData>>(balanceText);
  if (balancePatch != "") balance = sim::mergeBalance(balance, base::Json::parse(balancePatch));
  const auto pricing = base::parse<base::Ref<sim::PricingData>>(pricingText);
  if (pricingPatch != "") {
    const auto values = base::Json::parse(pricingPatch).asObject();
    for (const auto& name : values.keys()) {
      if (!values[name].isNumber()) throw base::Error(base::cat("CYBERLANE_PRICING: \"", name, "\" must be a number"));
      const auto coefficient = pricing->coefficients.get(name);
      pricing->coefficients.set(name, base::make<sim::PricingCoefficient>({
                                          .value = values[name].asNumber(),
                                          .why = coefficient.has() ? (*coefficient)->why : "set through CYBERLANE_PRICING",
                                      }));
    }
  }
  return base::make<MatchContent>({
      .mapId = mapId,
      .modeId = modeId,
      .map = base::parse<base::Ref<sim::MapData>>(mapText),
      .balance = balance,
      .mode = base::fromJson<base::Ref<sim::ModeData>>(mode, modeId),
      .pricing = pricing,
      .fingerprint = base::make<MatchContentFingerprint>({
          .map = fingerprint(mapText),
          .balance = fingerprint(balanceText + balancePatch),
          .mode = fingerprint(base::stringify(mode)),
          .pricing = fingerprint(pricingText + pricingPatch),
      }),
  });
}

}  // namespace cl::league
