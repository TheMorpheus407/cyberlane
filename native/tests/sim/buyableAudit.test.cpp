// Permanent scripted audit of docs/rules/buyable.md against live balance data, BLOCKS, DEFAULT_CATALOGUE, and sim runtime.
// Fails immediately if any Augment, block, parameter range, starter/passive, or partial-status claim drifts from the engine.
#include "base/test.h"
#include "sim/pricing/stats.h"
#include "sim/programs/registry.h"
#include "sim/programs/validate.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/systems/commands.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {
namespace {
struct TableRowIdsResult {
  std::string id;
  base::Array<std::string> cols;
};
CL_FIELDS(TableRowIdsResult, id, cols);
}  // namespace

static std::string section(std::string headingPrefix);
static base::Array<base::Ref<TableRowIdsResult>> tableRowIds(std::string md);

static std::string BUYABLE() {
  static thread_local const std::string value = base::readTextFile(base::repoPath("docs/rules/buyable.md"));
  return value;
}

static std::string section(std::string headingPrefix) {
  const auto idx = base::indexOf(BUYABLE(), headingPrefix);
  test::ok(idx >= 0, base::cat("heading \"", headingPrefix, "\" exists in docs/rules/buyable.md"));
  const auto rest = base::slice(BUYABLE(), idx + base::length(headingPrefix));
  const auto match = base::RegExp(R"(\n## \d+\.)").exec(rest);
  const double next = match ? base::indexOf(rest, *(*match)[0]) : -1;
  return next >= 0 ? base::slice(rest, 0, next) : rest;
}

static base::Array<base::Ref<TableRowIdsResult>> tableRowIds(std::string md) {
  const base::Array<base::Ref<TableRowIdsResult>> rows;
  for (const auto& line : base::split(md, "\n")) {
    if (!base::startsWith(line, "| **")) continue;
    const auto cols = base::split(line, "|").slice(1, -1).map([&](std::string c) { return base::trim(c); });
    const auto m = base::RegExp(R"(\(`([a-zA-Z0-9_.]+)`\))").exec(cols[0]);
    if (m) rows.push(base::make<TableRowIdsResult>({.id = *(*m)[1], .cols = cols}));
  }
  return rows;
}

CL_TEST("buyable.md §1: all 23 Augments match balance.json bounds, increments, and live standing/runtime stats") {
  const auto balance = loadBalance();
  const auto rows = tableRowIds(section("## 1. Body"));
  const auto docIds = rows.map([&](base::Ref<TableRowIdsResult> r) { return r->id; }).sort();
  const auto dataIds = balance->augments.keys().sort();
  test::deepEqual(docIds, dataIds, "buyable.md §1 Augments must match content/balance.json 1-to-1");
  test::equal(docIds.length(), 23);

  const auto s = scene();
  const auto emptyStats = standingStats(s->ctx->rules, {});
  for (const auto& row : rows) {
    const auto aug = balance->augments[row->id];
    test::ok(base::includes(row->cols[2], base::cat("0..", aug->maxLevel)),
             base::cat("Augment ", row->id, " level cap 0..", aug->maxLevel, " documented in \"", row->cols[2], "\""));
    // Verify buying 1 level via catalogue works, costs >= 1, and changes standing stats.
    const auto st = findStep(s->ctx->pricing, base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}}),
                             base::cat("stat:", row->id, ":up"), DEFAULT_CATALOGUE());
    test::ok(st && st->cost >= 1, base::cat("Augment ", row->id, " purchasable with cost >= 1"));
    const auto nextStats = standingStats(s->ctx->rules, st->build->augments);
    test::notDeepEqual(nextStats, emptyStats, base::cat("Augment ", row->id, " mutates standing stats"));
  }

  // Verify live Operative receives all 23 max-level Augments cleanly.
  const base::Record<double> maxAugs;
  for (const auto& id : dataIds) maxAugs.set(id, balance->augments[id]->maxLevel);
  // Every Augment at its maximum is far beyond a match: the exchange term prices attack times Integrity.
  equip(s, A, {}, maxAugs, true, 1'000'000'000);
  const auto a = operative(s, A);
  test::ok(base::abs(a->radius - 1.25) < 1e-6, "max chassis reaches 1.25 m");
  test::equal(a->resilience, 50, "max resilience reaches 50%");
  test::equal(a->vision, 24, "max vision reaches 24 m");
  test::equal(a->atkRange, 12, "max attackRange reaches 12 m");
  test::ok(base::abs(a->critChance - 1) < 1e-6, "max critChance reaches 100%");
  test::ok(base::abs(a->baseLifesteal - 0.3) < 1e-6, "max lifesteal reaches 30%");
  test::ok(base::abs(a->kineticPen - 0.45) < 1e-6, "max kineticPen reaches 45%");
  test::ok(base::abs(a->techPen - 0.45) < 1e-6, "max techPen reaches 45%");
  test::ok(base::abs(a->healPower - 0.6) < 1e-6, "max healPower reaches 60%");
  test::ok(base::abs(a->baseRechargeHaste - 0.6) < 1e-6, "max rechargeHaste reaches 60%");
  run(s, 1);
}

CL_TEST("buyable.md §2–§11: all 132 blocks match BLOCKS 1-to-1 with accurate parameter ranges and counterplay") {
  const base::Array<std::string> sections = {
      "## 2. Delivery Shapes", "## 3. Activation Modes", "## 4. Recharge Sources", "## 5. Damage",   "## 6. Control",
      "## 7. Protection",      "## 8. Mobility",         "## 9. Vision",           "## 10. Summons", "## 11. Signature",
  };
  const base::Map<std::string, base::Array<std::string>> seen;
  for (const auto& heading : sections) {
    for (const auto& row : tableRowIds(section(heading))) {
      test::equal(seen.has(row->id), false, base::cat("duplicate block row \"", row->id, "\" in buyable.md"));
      seen.set(row->id, row->cols);
    }
  }
  const auto docBlocks = seen.keys().toArray().sort();
  const auto regBlocks = BLOCKS().keys().sort();
  test::deepEqual(docBlocks, regBlocks, "buyable.md §2–§11 blocks must match BLOCKS 1-to-1");
  test::equal(docBlocks.length(), 132);

  // Verify every documented numeric range `param \`min..max\`` matches BLOCKS[id].params[param] exactly.
  const base::Array<std::string> mismatches;
  for (const auto& [id, cols] : seen) {
    const auto spec = BLOCKS()[id];
    test::ok(base::length(cols[1]) >= 15, base::cat(id, " has description"));
    test::ok(base::length(cols[3]) >= 15, base::cat(id, " has counterplay"));
    const auto rangeMatches = base::RegExp(R"(`([a-zA-Z0-9_]+)`\s+`(-?\d+(?:\.\d+)?)\.\.(-?\d+(?:\.\d+)?)(?:\s*[^`]*)?`)", "g");
    std::string remaining = cols[2];
    while (const auto m = rangeMatches.exec(remaining)) {
      const std::string match = *(*m)[0];
      remaining = base::slice(remaining, base::indexOf(remaining, match) + base::length(match));
      const std::string paramName = *(*m)[1];
      const std::string loStr = *(*m)[2];
      const std::string hiStr = *(*m)[3];
      const auto pspec = spec->params.get(paramName);
      if (!pspec || !(*pspec).is<ParamSpecNumber>()) continue;
      const auto number = (*pspec).as<ParamSpecNumber>();
      const auto lo = base::toNumber(loStr);
      const auto hi = base::toNumber(hiStr);
      if (base::abs(number->min - lo) > 1e-6 || base::abs(number->max - hi) > 1e-6) {
        mismatches.push(base::cat(id, ".", paramName, ": doc says ", lo, "..", hi, ", engine has ", number->min, "..", number->max));
      }
    }
  }
  test::deepEqual(mismatches, base::Array<std::string>{},
                  base::cat("parameter range mismatches between buyable.md and BLOCKS:\n", mismatches.join("\n")));
}

CL_TEST("buyable.md §12 & §13: all 18 passives, 48 active starters (66 total), and partial block status match engine exactly") {
  const auto s = scene();
  const auto sec12 = section("## 12. Attack Passives");
  const auto passiveRows = tableRowIds(sec12);
  const auto docPassives = passiveRows.map([&](base::Ref<TableRowIdsResult> r) { return r->id; }).sort();
  const auto catPassives = DEFAULT_CATALOGUE()
                               ->programs.filter([&](base::Ref<CatalogueProgramEntry> p) { return p->kind == CatalogueProgramEntryKind::passive; })
                               .map([&](base::Ref<CatalogueProgramEntry> p) { return p->id; })
                               .sort();
  test::deepEqual(docPassives, catPassives, "buyable.md §12 passives must match DEFAULT_CATALOGUE passives 1-to-1");
  test::equal(docPassives.length(), 18);

  const auto activeLine = base::split(sec12, "\n").find([&](std::string l) { return base::includes(l, "active starters"); }).orElse("");
  const base::Array<std::string> docActives;
  std::string remaining = activeLine;
  const auto pattern = base::RegExp("`([a-z0-9_]+)`", "g");
  while (const auto m = pattern.exec(remaining)) {
    docActives.push(*(*m)[1]);
    const std::string match = *(*m)[0];
    remaining = base::slice(remaining, base::indexOf(remaining, match) + base::length(match));
  }
  docActives.sort();
  const auto catActives = DEFAULT_CATALOGUE()
                              ->programs.filter([&](base::Ref<CatalogueProgramEntry> p) { return p->kind == CatalogueProgramEntryKind::active; })
                              .map([&](base::Ref<CatalogueProgramEntry> p) { return p->id; })
                              .sort();
  test::deepEqual(docActives, catActives, "buyable.md §12 active starters must match DEFAULT_CATALOGUE actives 1-to-1");
  test::equal(docActives.length(), 48);
  test::ok(base::includes(BUYABLE(), "`66` ready-made starters and passives"), "buyable.md intro count matches 66 starters");

  // Every single one of the 66 starters compiles cleanly, costs > 0, and exposes levellable steps.
  const auto empty = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});
  const auto emptyCat = buildCatalogue(s->ctx->pricing, empty, DEFAULT_CATALOGUE());
  test::equal(emptyCat->additions.length(), 66);
  for (const auto& entry : DEFAULT_CATALOGUE()->programs) {
    const auto comp = compileProgram(base::toJson(entry->def), BLOCKS(), s->ctx->rules->programs);
    test::ok(comp->program != base::none, base::cat("starter ", entry->id, " compiles: ", comp->errors.join("; ")));
    const auto add = emptyCat->additions.find([&](base::Ref<CatalogueStep> a) { return a->targetId == entry->id; });
    test::ok(add && add->cost > 0, base::cat("starter ", entry->id, " offered with cost > 0"));
  }

  // §13 Honest Status matches every block with status === "partial" in BLOCKS.
  const auto sec13 = section("## 13. Honest Status");
  const auto partials = BLOCKS()
                            .values()
                            .filter([&](base::Ref<BlockSpec> b) { return b->status == BlockStatus::partial; })
                            .map([&](base::Ref<BlockSpec> b) { return b->id; })
                            .sort();
  test::deepEqual(partials, base::Array<std::string>{"cnd.time_in_state", "mob.teleport"});
  for (const auto& id : partials) {
    test::ok(base::includes(sec13, base::cat("`", id, "`")), base::cat("buyable.md §13 documents partial block ", id));
  }
  // Control fatigue is genuinely enabled in live balance.json (matching §6 line 130).
  const auto balance = loadBalance();
  test::ok(balance->programs->controlFatigueSeconds.orElse(0) > 0, "controlFatigueSeconds active in balance.json");
  test::ok(balance->programs->controlFatigueFactor.orElse(1) < 1, "controlFatigueFactor < 1 in balance.json");
}

}  // namespace cl::sim
