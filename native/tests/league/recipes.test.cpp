// The recipe probe and the build comparison: the examples are valid and priced, every recipe of the survey is
// either rebuilt or listed with what is missing, no name from another game is in the game's content, and the
// comparison plays builds against each other with swapped sides.
#include <string>
#include <tuple>

#include "base/test.h"
#include "bots/builds.h"
#include "league/compare.h"
#include "league/content.h"
#include "league/host.h"
#include "league/match.h"
#include "league/recipes.h"
#include "league/reference.h"
#include "league/replay.h"

namespace cl::league {

CL_TEST("recipes: at least twenty of the forty are valid definitions with a price and a breakdown") {
  const auto content = loadContent("district", "4v4");
  const auto recipes = loadRecipes();
  const auto results = probeRecipes(content->balance, content->pricing, content->mode->windowTicks, recipes);
  test::ok(results.length() >= 20, base::cat(results.length(), " examples"));
  for (const auto& r : results) {
    test::ok(r->valid, base::cat(r->file, ": ", r->errors.join(" | ")));
    test::ok(r->price >= 25 && r->breakdown != base::none, base::cat(r->file, ": priced"));
    test::ok(r->breakdown->programs.every([](base::Ref<sim::ProgramPrice> p) { return p->lines.length() > 0; }),
             base::cat(r->file, ": every Program has lines in its breakdown"));
    test::ok(r->fidelity == "full" || r->missing.asArray().length() > 0, base::cat(r->file, ": an approximate rebuild says what is missing"));
    test::ok(base::length(r->class_.asString()) > 20, base::cat(r->file, ": describes its mechanic class"));
  }
  const auto text = formatRecipes(results, true);
  test::match(text, "20 example recipes, 20 valid");
  test::match(text, "not built, with the block that is missing:");
}

CL_TEST("recipes: every one of the forty is either rebuilt or listed with the block that is missing") {
  const auto built = loadRecipes().map([](base::Ref<RecipeFile> r) { return r->recipe.asNumber(); });
  const auto all = built.concat(NOT_BUILT().map([](base::Ref<NotBuiltEntry> n) { return n->recipe; })).sort([](double a, double b) { return a - b; });
  test::deepEqual(all, base::Array<double>::filled(40, 0).map([](double, double i) { return i + 1; }));
  for (const auto& n : NOT_BUILT()) test::ok(base::length(n->missing) > 8, base::cat("recipe ", n->recipe, " names its missing block"));
}

CL_TEST("recipes: no name from another game is in the game's content") {
  // Names of characters, items, and abilities from other games plus explicitly banned trademarks.
  const base::Array<std::string> foreign = {
      "ezreal",
      "mystic shot",
      "caitlyn",
      "peacemaker",
      "cease and desist",
      "ashe",
      "crystal arrow",
      "orianna",
      "shockwave",
      "annie",
      "tibbers",
      "vayne",
      "silver bolts",
      "miss fortune",
      "strut",
      "kalista",
      "rend",
      "nautilus",
      "dredge",
      "yasuo",
      "wind wall",
      "bard",
      "zilean",
      "chronoshift",
      "ekko",
      "chronobreak",
      "fiora",
      "riposte",
      "lee sin",
      "dragon's rage",
      "pudge",
      "meat hook",
      "shadow demon",
      "disruption",
      "dark seer",
      "zeus",
      "thundergod",
      "techies",
      "proximity mine",
      "faceless void",
      "chronosphere",
      "invoker",
      "ymir",
      "merlin",
      "puppet",
      "gladiator",
      "showdown",
      "symmetra",
      "lucio",
      "crossfade",
      "mercy",
      "resurrect",
      "tracer",
      "recall",
      "baptiste",
      "deadlock",
      "annihilation",
      "cypher",
      "trapwire",
      "sova",
      "recon bolt",
      "astra",
      "kill contract",
      "paladin",
      "magic missile",
      "league of legends",
      "dota",
      "overwatch",
      "valorant",
      "diablo",
      "smite",
      "phoenix",
      "halo",
      "spellblade",
      "lifeline",
      "oracle",
      "chrono",
      "aegis",
      "prowler",
      "ghost cloak",
      "ghost step",
      "golden freeze",
      "deadshot",
      "spellburn",
      "zhonya",
      "sterak",
      "sheen",
      "thornmail",
      "sunfire",
      "black king",
      "aether lens",
      "dagon",
      "aghanim",
      "roshan",
      "nashor",
  };
  const auto root = joinPath(CONTENT_DIR(), "..");
  const auto texts = loadRecipes().map([](base::Ref<RecipeFile> r) { return std::tuple{r->file, base::toLowerCase(base::stringify(r))}; });
  texts.push({"bot builds", base::toLowerCase(base::stringify(bots::BUILDS()))});
  texts.push({"pricing.json", base::toLowerCase(base::readTextFile(joinPath(CONTENT_DIR(), "pricing.json")))});
  texts.push({"catalogue.json", base::toLowerCase(base::readTextFile(joinPath(CONTENT_DIR(), "catalogue.json")))});
  texts.push({"docs/rules/buyable.md", base::toLowerCase(base::readTextFile(joinPath(root, "docs", "rules", "buyable.md")))});
  texts.push({"docs/shop-catalogue.md", base::toLowerCase(base::readTextFile(joinPath(root, "docs", "shop-catalogue.md")))});
  const auto blocksDir = joinPath(root, "native", "sim", "programs", "blocks");
  for (const auto& file : base::readDir(blocksDir)) {
    if (!base::endsWith(file, ".h") && !base::endsWith(file, ".cpp")) continue;
    texts.push({base::cat("blocks/", file), base::toLowerCase(base::readTextFile(joinPath(blocksDir, file)))});
  }
  for (const auto& [where, text] : texts) {
    for (const auto& name : foreign) {
      // Whole words only: "rend" must not match "render", "bard" not "bombard".
      const bool hit = base::RegExp(base::cat("(^|[^a-z])", name, "([^a-z]|$)")).test(text);
      test::ok(!hit, base::cat(where, " contains \"", name, "\""));
    }
  }
}

CL_TEST("reference: docs/design/programs-reference.md is what the register and the pricing data say") {
  const auto text = programsReference(loadContent("district", "4v4")->pricing);
  const auto file = base::readTextFile(joinPath(CONTENT_DIR(), "..", "docs", "design", "programs-reference.md"));
  test::equal(file, text, "out of date: run node packages/league/src/cli/reference.ts");
  test::match(text, R"(\| `del\.line` \| 1 \| done \|)");
  test::match(text, R"(\| `creditsPerValue` \| 1\.3 \|)");
  test::match(text, R"(\| `speed` \| 5 to 80 m/s \|)");
}

CL_TEST("compare: every build meets every other on both sides, and the table shows win rates next to prices") {
  const auto content = loadContent("backstreet", "1v1");
  const auto r = compareBuilds(
      content, base::make<CompareOptions>(
                   {.seeds = {1}, .builds = base::Array<std::string>{"burst", "dodger", "augments"}, .sampleMinutes = base::Array<double>{2, 5}}));
  test::equal(r->matches, 3 * 2, "three pairings, one seed, two sides");
  test::equal(r->unfinished, 0);
  for (const auto& b : r->builds) {
    test::equal(b->matches, 4);
    test::ok(b->priceAt[0] > 500 && b->priceAt[1] > b->priceAt[0], base::cat(b->name, ": prices grow over the match: ", b->priceAt.join(", ")));
  }
  test::equal(r->builds.reduce([](double n, base::Ref<BuildResult> b) { return n + b->wins; }, 0.0) +
                  r->pairs.reduce([](double n, base::Ref<PairResult> p) { return n + p->other; }, 0.0),
              r->matches, "every match has one winner or none");
  test::ok(r->builds.find([](base::Ref<BuildResult> b) { return b->name == "burst"; })->casts > 5, "the build with Programs casts them");
  // A build without Programs casts nothing, except the Uplink where every Operative holds one.
  const auto innateUplink = loadContent("backstreet", "1v1")->balance->innateUplink;
  if (!innateUplink || !innateUplink->enabled) {
    test::equal(r->builds.find([](base::Ref<BuildResult> b) { return b->name == "augments"; })->casts, 0);
  }
  const auto text = formatComparison(r);
  test::match(text, "backstreet 1v1: 3 builds, 1 seeds, sides swapped: 2 matches per pairing, 6 in all");
  test::match(text, R"(P@2min\s+P@5min)");
  test::ok(base::toJson(outliers(r)).isArray());
}

CL_TEST("compare: a match between builds with Programs replays to identical hashes") {
  const auto content = loadContent("backstreet", "2v2");
  const auto matchResult = runMatch(
      content, base::make<MatchOptions>({.seed = 4,
                                         .roster = base::Array<base::Ref<BotSpec>>{base::make<BotSpec>({.type = "poke", .lane = "mid"}),
                                                                                   base::make<BotSpec>({.type = "tank", .lane = "mid"})},
                                         .rosterB = base::Array<base::Ref<BotSpec>>{base::make<BotSpec>({.type = "zone", .lane = "mid"}),
                                                                                    base::make<BotSpec>({.type = "assassin", .lane = "mid"})}}));
  const auto log = matchResult->log;
  const auto summary = matchResult->summary;
  test::equal(summary->finished, true);
  test::ok(summary->players.every([](base::Ref<PlayerSummary> p) { return p->programs.length() >= 2 && p->casts > 0; }),
           "all four bought Programs and cast them");
  const auto r = replayMatch(content, log);
  test::deepEqual(r->problems, base::Array<std::string>{});
  test::equal(r->finalHash, summary->finalHash);
  // The same match again gives the same hash; another pricing file would be reported.
  test::equal(runMatch(content, base::make<MatchOptions>(
                                    {.seed = 4,
                                     .roster = base::Array<base::Ref<BotSpec>>{base::make<BotSpec>({.type = "poke", .lane = "mid"}),
                                                                               base::make<BotSpec>({.type = "tank", .lane = "mid"})},
                                     .rosterB = base::Array<base::Ref<BotSpec>>{base::make<BotSpec>({.type = "zone", .lane = "mid"}),
                                                                                base::make<BotSpec>({.type = "assassin", .lane = "mid"})}}))
                  ->summary->finalHash,
              summary->finalHash);
  const auto other = base::make<MatchContent>(*content);
  other->fingerprint = base::make<MatchContentFingerprint>(*content->fingerprint);
  other->fingerprint->pricing = "0000000000000000";
  test::ok(replayMatch(other, log)->problems.some([](std::string p) { return base::RegExp(R"(pricing\.json differs)").test(p); }));
}

}  // namespace cl::league
