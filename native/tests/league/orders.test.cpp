// Purchase orders in play: an order handed to a script or to the TypeScript bot is the order it buys in,
// upgrades included; an order from the order file and the same order handed over play the same match; and
// every seat goes home by the Uplink it holds without buying it.
#include "base/test.h"
#include "league/content.h"
#include "league/host.h"
#include "league/meta/playstyles.h"
#include "league/scriptLeague.h"
#include "league/scripts.h"

namespace cl::league {

static base::Ref<Order> EARLY_UPGRADE() {
  static thread_local const auto value =
      base::make<Order>({.opening = {base::make<OrderStepProgram>({.program = "needle"}), base::make<OrderStepAugment>({.augment = "compute"}),
                                     base::make<OrderStepReplace>({.replace = "needle", .program = "bodkin", .at = 2500}),
                                     base::make<OrderStepProgram>({.program = "lance"}), base::make<OrderStepAugment>({.augment = "integrity"})},
                         .cycle = {"compute", "integrity", "weapon"}});
  return value;
}

CL_TEST("orders in play: the script and the TypeScript bot buy an upgrade at its moment and never buy the old Program back") {
  const auto kits = loadKits();
  // Without the sale lock: a Program used in the last 45 seconds cannot be swapped, and since balance round 3
  // neither a respawn nor a trip home outlasts that for a Program its owner keeps casting. The planner's part
  // (the moment, the swap, not buying back) is what this test is about; with the lock the step waits.
  const auto before = getEnv("CYBERLANE_BALANCE");
  setEnv("CYBERLANE_BALANCE", base::stringify(base::JsonObject{{"credits", base::JsonObject{{"usedProgramLockSeconds", 0}}}}));
  const auto content = loadContent("backstreet", "1v1");
  if (before == base::none)
    deleteEnv("CYBERLANE_BALANCE");
  else
    setEnv("CYBERLANE_BALANCE", *before);
  const BuildBook book = {{"early", specOf("early", EARLY_UPGRADE(), kits["needle"])},
                          {"late", specOf("late", HAND_ORDERS()["needle"], kits["needle"])}};
  for (const auto& type : base::Array<std::string>{"ord:needle:early", "ts:early"}) {
    const auto result = runScriptMatch(
        content, base::make<MatchOptions>(
                     {.seed = 2, .roster = teamOf(content, type, book), .rosterB = teamOf(content, "lua:bot-baseline"), .maxMinutes = 9}));
    const auto summary = result->summary;
    const auto scripts = result->scripts;
    const auto mine = summary->players[0];
    test::ok(mine->programs.includes("bodkin") && !mine->programs.includes("needle"),
             base::cat(type, " after nine minutes: ", mine->programs.join(", ")));
    test::ok(mine->programs.includes("lance"), base::cat(type, ": the order goes on after the upgrade"));
    test::ok(!mine->programs.includes("uplink"), base::cat(type, ": the Uplink is held, not bought: it is not in the build"));
    test::deepEqual(scripts.flatMap([&](base::Ref<ScriptReport> s) { return s->log.concat(s->logTail); }).filter([&](std::string l) {
      return base::includes(l, "purchase refused");
    }),
                    base::Array<std::string>{});
  }
  // The same script with the upgrade at 7000 Credits has not made it after four minutes.
  const auto summary =
      runScriptMatch(
          content,
          base::make<MatchOptions>(
              {.seed = 2, .roster = teamOf(content, "ord:needle:late", book), .rosterB = teamOf(content, "lua:bot-baseline"), .maxMinutes = 4}))
          ->summary;
  test::ok(summary->players[0]->programs.includes("needle") && !summary->players[0]->programs.includes("bodkin"),
           summary->players[0]->programs.join(", "));
}

CL_TEST("orders in play: a script without Programs goes home by the Uplink it holds, and pays nothing for it") {
  const auto content = loadContent("backstreet", "1v1");
  test::equal(content->balance->innateUplink ? base::Opt<bool>(content->balance->innateUplink->enabled) : base::none, true);
  const auto summary =
      runScriptMatch(content,
                     base::make<MatchOptions>(
                         {.seed = 3, .roster = teamOf(content, "lua:bot-baseline"), .rosterB = teamOf(content, "augments"), .maxMinutes = 10}))
          ->summary;
  for (const auto& p : summary->players) {
    test::deepEqual(p->programs, base::Array<std::string>{}, base::cat("seat ", p->seat, " (", p->bot, "): nothing but Augments in the build"));
    test::ok(p->casts > 0, base::cat("seat ", p->seat, " (", p->bot, ") channelled its Uplink at least once: ", p->casts, " casts"));
    test::equal(p->creditsSpent, p->buildPrice, "everything spent is in the price of the Augments");
  }
}

CL_TEST("orders in play: the order file and the same order handed over are the same player") {
  // Without an order file every script plays the order written in its main.lua, and there is nothing to compare.
  if (!base::fileExists(ORDER_FILE())) return;
  const auto kits = loadKits();
  const auto content = loadContent("backstreet", "1v1");
  const auto file = readOrderFile();
  const auto orders = file->orders.get(base::str(content->mode->teamSize));
  test::ok(orders && orders->get("needle") && orders->get("mire"), "orders.json has the orders of the 1v1");
  const BuildBook book = {{"n", specOf("n", (*orders)["needle"], kits["needle"])}, {"m", specOf("m", (*orders)["mire"], kits["mire"])}};
  const auto fromFile = playPairing(content, base::make<Pairing>({.a = "lua:bot-needle", .b = "lua:bot-mire", .seed = 4}), false, 30);
  const auto handed = playPairing(content, base::make<Pairing>({.a = "ord:needle:n", .b = "ord:mire:m", .seed = 4}), false, 30, book);
  for (const auto& key : base::Array<std::string>{"winner", "minutes", "kills", "lastHits", "casts", "windows"}) {
    test::deepEqual(base::toJson(handed)[key], base::toJson(fromFile)[key], key);
  }
}

}  // namespace cl::league
