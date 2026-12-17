// The hunt's block-level evidence: which blocks a played build carries, what a block's row says, and candidates
// made to carry a wanted block.
#include "base/test.h"
#include "bots/builds.h"
#include "league/content.h"
#include "league/hunt/blockCoverage.h"
#include "league/hunt/seeds.h"
#include "league/hunt/targeted.h"
#include "league/search/evaluate.h"
#include "sim/math/prng.h"
#include "sim/pricing/preview.h"

namespace cl::league {

static base::Json WALL();
static base::Ref<bots::BuildSpec> spec(base::Array<base::Json> programs);
static base::Ref<SearchEvaluation> evaluation(double rate, double low);
static base::Ref<CoverageRecord> record(std::string id, base::Array<base::Json> programs, double screen,
                                        base::Null<base::Array<double>> confirm = base::none);

static base::Json WALL() {
  static thread_local const base::Json value = base::JsonObject{
      {"id", "w"},
      {"name", "w"},
      {"root", base::JsonObject{
                   {"block", "act.active"},
                   {"charges", base::JsonObject{{"block", "act.charges"},
                                                {"max", 1},
                                                {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 18}}}}}},
                   {"do", base::JsonArray{base::JsonObject{{"block", "wld.wall"}, {"range", 9}, {"width", 4}, {"seconds", 4}, {"integrity", 0}}}}}}};
  return value;
}

static base::Ref<bots::BuildSpec> spec(base::Array<base::Json> programs) {
  return base::make<bots::BuildSpec>({.name = "x",
                                      .idea = "",
                                      .opening = base::Array<bots::Step>{base::make<bots::StepAugment>({.augment = "weapon"})}.concat(
                                          programs.map([](base::Json program) -> bots::Step {
                                            return base::make<bots::StepProgram>({.program = base::castJson<base::Ref<sim::ProgramDef>>(program)});
                                          })),
                                      .kit = {},
                                      .plans = {{"weapon"}},
                                      .dodge = true,
                                      .uplink = base::none});
}

static base::Ref<SearchEvaluation> evaluation(double rate, double low) {
  auto result = base::make<SearchEvaluation>({});
  result->rate = rate;
  result->interval = base::make<Interval>({.low = low, .high = 1});
  result->games = 40;
  result->wins = rate * 40;
  return result;
}

static base::Ref<CoverageRecord> record(std::string id, base::Array<base::Json> programs, double screen, base::Null<base::Array<double>> confirm) {
  return base::make<CoverageRecord>(
      {.id = id,
       .spec = spec(programs),
       .screen = evaluation(screen, 0),
       .confirm = confirm ? base::Null<base::Ref<SearchEvaluation>>(evaluation((*confirm)[0], (*confirm)[1])) : base::none});
}

CL_TEST("hunt blocks: a played build's blocks are those of the Programs it buys, slots included") {
  test::deepEqual(blocksOfSpec(spec({WALL()})), base::Array<std::string>{"act.active", "act.charges", "rch.time", "wld.wall"});
  test::deepEqual(blocksOfSpec(spec({})), base::Array<std::string>{});
}

CL_TEST("hunt blocks: a row passes on enough clean builds, fails on a confirmed breach, and says when it is thin or never generated") {
  const base::Array<base::Ref<CoverageRecord>> clean;
  for (double i = 0; i < MIN_SCREENED; i++) {
    clean.push(record(base::cat("c", i), {WALL()}, 0.4 + i * 0.01));
  }
  const auto rows = [&](base::Array<base::Ref<CoverageRecord>> records) {
    base::Map<std::string, base::Ref<BlockCoverage>> result;
    for (const auto& r : blockCoverage(records, {"wld.wall", "wld.enclosure", "rch.time"}, 0.65, 0.55)) {
      result.set(r->block, r);
    }
    return result;
  };
  const auto passed = rows(clean);
  test::equal(passed.get("wld.wall")->status, CoverageStatus::passed);
  test::equal(passed.get("wld.wall")->screened, MIN_SCREENED);
  test::equal(passed.get("wld.wall")->bestId, base::cat("c", MIN_SCREENED - 1));
  test::equal(passed.get("wld.enclosure")->status, CoverageStatus::not_generated);
  test::equal(rows(clean.slice(0, 3)).get("wld.wall")->status, CoverageStatus::thin);
  // High in screening alone is no breach; a confirmed rate above the ceiling with its lower bound above 55 % is.
  test::equal(rows(clean.concat({record("hot", {WALL()}, 0.9)})).get("wld.wall")->status, CoverageStatus::passed);
  test::equal(rows(clean.concat({record("edge", {WALL()}, 0.9, base::Array<double>{0.7, 0.5})})).get("wld.wall")->status, CoverageStatus::passed);
  const auto failed = rows(clean.concat({record("breach", {WALL()}, 0.9, base::Array<double>{0.8, 0.7})}));
  test::equal(failed.get("wld.wall")->status, CoverageStatus::not_passed);
  test::equal(failed.get("rch.time")->breaches, 1, "every block of the breaching build carries the mark");
  test::match(formatBlockCoverage(failed.values().toArray()).join("\n"), R"(\| `wld\.wall` \| not passed \| 9 \| 1 \| 80\.0% \| `breach` \| 1 \|)");
}

CL_TEST("hunt blocks: the least-played wanted block is asked for next, and a candidate made for a block carries it inside its band") {
  const base::Array<base::Ref<CoverageRecord>> played = {record("a", {WALL()}, 0.5)};
  test::equal(leastCovered(played.map([](base::Ref<CoverageRecord> r) { return base::make<LeastCoveredPlayed>({.spec = r->spec}); }),
                           {"wld.wall", "wld.enclosure"}),
              "wld.enclosure");
  test::equal(leastCovered(played.map([](base::Ref<CoverageRecord> r) { return base::make<LeastCoveredPlayed>({.spec = r->spec}); }), {}),
              base::none);
  const auto content = loadContent("backstreet", "1v1");
  const auto preview = sim::createPreview(content->balance, content->pricing, content->mode->windowTicks);
  const auto rng = sim::createPrng(7);
  const auto band = PRICE_BANDS()[PRICE_BANDS().length() - 1];
  for (const auto& block : base::Array<std::string>{"wld.enclosure", "mob.portal", "def.projectile_block"}) {
    const auto made = targetedCandidate(rng, preview, band, block);
    test::ok(made.has(), base::cat("a build with ", block));
    test::ok(blocksOfSpec(made->spec).includes(block), made->origin);
    test::ok(openingBuildPrice(preview, made->spec) >= 0, base::cat(block, ": a legal opening"));
  }
}

}  // namespace cl::league
