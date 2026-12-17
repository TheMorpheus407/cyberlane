// node packages/league/src/cli/dose.ts --objective relay|wrecker|BITE|OVERCLOCK|ESCORT --factor 2 [--alone]
// node packages/league/src/cli/dose.ts --off
//
// Prints a patch for CYBERLANE_BALANCE that scales the effect of one neutral objective (M5), for dose curves:
//
//   CYBERLANE_BALANCE="$(npm run -s dose -- --objective relay --factor 2)" npm run scripts -- duel ...
//
// What "the effect" is, per objective:
//   relay      the income per second (its sight is not scaled)
//   wrecker    Integrity and damage of the mech (the neutral machine is not scaled)
//   BITE       the share of the slow and the damage of the burn
//   OVERCLOCK  both boosts
//   ESCORT     the vision radius of the Sensors
// --alone switches the other two buffs off, so that a curve for one buff is not mixed with the others.
// --off switches every buff and both objectives off (the rules as they were before M5).
#include "league/cli/dose.h"

#include "base/host.h"
#include "league/args.h"
#include "league/content.h"
#include "league/host.h"
#include "sim/content/data.h"

namespace cl::league {

static base::Array<std::string> BUFFS();
static base::Json scaled(base::Json node, double f);

static base::Array<std::string> BUFFS() {
  static thread_local const base::Array<std::string> value = {"ESCORT", "BITE", "OVERCLOCK"};
  return value;
}

namespace {

using Node = base::Record<base::Json>;

}  // namespace

/** A copy of a Program definition tree with the effect parameters of the buff blocks scaled. */
static base::Json scaled(base::Json node, double f) {
  if (node.isArray()) return node.asArray().map([&](base::Json n) { return scaled(n, f); });
  if (node.typeOf() != "object" || node.isNull()) return node;
  const Node src = node.asObject();
  const Node out{};
  for (const auto& key : src.keys()) out.set(key, scaled(src[key], f));
  const auto num = [&](std::string key, double max) {
    if (src.get(key).orElse(base::Json{}).isNumber()) out.set(key, base::min(max, src[key].asNumber() * f));
  };
  if (node["block"] == "cc.slow") num("pct", 0.9);
  if (node["block"] == "st.boost") num("amount", 5);
  if (node["block"] == "wld.sensor") num("vision", 30);
  if (node["block"] == "dmg.dot" || node["block"] == "dmg.direct") {
    const base::Json a = node["amount"];
    if (a.isNumber())
      out.set("amount", a.asNumber() * f);
    else if (a.typeOf() == "object" && !a.isNull()) {
      const Node amount{};
      if (a.isArray()) {
        for (double k = 0; k < a.asArray().length(); k++) {
          amount.set(base::str(k), a[k].isNumber() ? a[k].asNumber() * f : a[k]);
        }
      } else {
        for (const auto& k : a.asObject().keys()) amount.set(k, a[k].isNumber() ? a[k].asNumber() * f : a[k]);
      }
      out.set("amount", amount);
    }
  }
  return out;
}

base::Record<base::Json> dosePatch(base::Ref<sim::BalanceData> balance, std::string objective, double factor, bool alone) {
  if (objective == "relay") return {{"objectives", Node{{"relay", Node{{"incomePerSecond", balance->objectives->relay->incomePerSecond * factor}}}}}};
  if (objective == "wrecker") {
    const auto mech = balance->objectives->wrecker->mech;
    return {{"objectives", Node{{"wrecker", Node{{"mech", Node{{"integrity", mech->integrity * factor},
                                                               {"attack", Node{{"damage", mech->attack->damage * factor}}}}}}}}}};
  }
  if (!BUFFS().includes(objective)) throw base::Error("unknown objective \"" + objective + "\" (relay, wrecker, " + BUFFS().join(", ") + ")");
  const Node buffs{{objective, Node{{"programs", scaled(balance->buffs[objective]->programs, factor)}}}};
  if (alone) {
    for (const auto& other : BUFFS()) {
      if (other != objective) buffs.set(other, Node{{"implemented", false}});
    }
  }
  return {{"buffs", buffs}};
}

base::Record<base::Json> offPatch() {
  const Node buffs{};
  for (const auto& b : BUFFS()) buffs.set(b, Node{{"implemented", false}});
  return {{"buffs", buffs}, {"objectives", Node{{"relay", Node{{"implemented", false}}}, {"wrecker", Node{{"implemented", false}}}}}};
}

double doseMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  if (args->options.has("off")) {
    base::consoleLog(base::stringify(offPatch()));
    return 0;
  }
  if (args->options.get("objective").orElse("").empty()) {
    base::consoleError("usage: dose.ts --objective relay|wrecker|BITE|OVERCLOCK|ESCORT --factor <number> [--alone]   or   dose.ts --off");
    return 1;
  }
  const auto balance = base::parse<base::Ref<sim::BalanceData>>(base::readTextFile(joinPath(CONTENT_DIR(), "balance.json")));
  base::consoleLog(base::stringify(
      dosePatch(balance, args->options["objective"], base::toNumber(args->options.get("factor").orElse("1")), args->options.has("alone"))));
  return 0;
}

}  // namespace cl::league
