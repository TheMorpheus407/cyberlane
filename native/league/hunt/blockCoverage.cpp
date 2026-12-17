// Block-level evidence of a hunt: which blocks the candidates actually carried into their matches, and what
// the search found with them. The ranked checklist of a hunt is filled from this table.
#include "league/hunt/blockCoverage.h"

#include "bots/shop.h"
#include "sim/programs/types.h"

namespace cl::league {

/** Ids of the blocks in the Programs a build buys. The price fitting may have dropped Programs of the genome. */
base::Array<std::string> blocksOfSpec(base::Ref<bots::BuildSpec> spec) {
  const base::Set<std::string> seen;
  base::Fn<void(base::Json)> walk;
  walk = [&](base::Json node) {
    if (node.isArray()) {
      for (const auto& k : node.asArray()) walk(k);
      return;
    }
    if (node.isNull() || node.typeOf() != "object") return;
    const base::Json n = node;
    if (n["block"].isString()) seen.add(n["block"].asString());
    for (const auto& key : n.asObject().keys()) walk(n[key]);
  };
  for (const auto& step : spec->opening) {
    if (step.is<bots::StepProgram>() || step.is<bots::StepReplace>()) {
      const auto program = step.is<bots::StepProgram>() ? step.as<bots::StepProgram>()->program : step.as<bots::StepReplace>()->program;
      if (program->id != "uplink") walk(program->root);
    }
  }
  return seen.values().toArray().sort();
}

base::Array<base::Ref<BlockCoverage>> blockCoverage(base::Array<base::Ref<CoverageRecord>> records, base::Array<std::string> blocks, double ceiling,
                                                    double lower) {
  const base::Map<std::string, base::Ref<BlockCoverage>> rows;
  for (const auto& block : blocks) {
    rows.set(
        block,
        base::make<BlockCoverage>(
            {.block = block, .screened = 0, .confirmed = 0, .bestRate = 0, .bestId = "", .breaches = 0, .status = CoverageStatus::not_generated}));
  }
  for (const auto& r : records) {
    const auto ev = r->confirm.orElse(r->screen);
    const bool breach = r->confirm.has() && (*r->confirm)->rate > ceiling && (*r->confirm)->interval->low > lower;
    for (const auto& block : blocksOfSpec(r->spec)) {
      const auto row = rows.get(block);
      if (!row.has()) continue;
      (*row)->screened++;
      if (r->confirm.has()) (*row)->confirmed++;
      if (breach) (*row)->breaches++;
      if (ev->rate > (*row)->bestRate) {
        (*row)->bestRate = ev->rate;
        (*row)->bestId = r->id;
      }
    }
  }
  for (const auto& row : rows.values()) {
    row->status = row->breaches > 0               ? CoverageStatus::not_passed
                  : row->screened >= MIN_SCREENED ? CoverageStatus::passed
                  : row->screened > 0             ? CoverageStatus::thin
                                                  : CoverageStatus::not_generated;
  }
  return rows.values().toArray().sort(
      [&](base::Ref<BlockCoverage> a, base::Ref<BlockCoverage> b) { return base::less(a->block, b->block) ? -1 : 1; });
}

/** The target block that has been played least so far, ties in the order given. */
base::Null<std::string> leastCovered(base::Array<base::Ref<LeastCoveredPlayed>> played, base::Array<std::string> targets) {
  if (targets.length() == 0) return base::none;
  const base::Map<std::string, double> count;
  for (const auto& b : targets) count.set(b, 0);
  for (const auto& r : played) {
    for (const auto& b : blocksOfSpec(r->spec)) {
      if (count.has(b)) count.set(b, count.get(b).orElse(0) + 1);
    }
  }
  std::string best = targets[0];
  for (const auto& b : targets)
    if (count.get(b).orElse(0) < count.get(best).orElse(0)) best = b;
  return best;
}

base::Array<std::string> formatBlockCoverage(base::Array<base::Ref<BlockCoverage>> rows) {
  const base::Array<std::string> lines;
  const auto by = [&](CoverageStatus s) {
    return rows.filter([&](base::Ref<BlockCoverage> r) { return r->status == s; }).length();
  };
  lines.push("## Block coverage");
  lines.push("");
  lines.push(base::cat("A block is **passed** when at least ", MIN_SCREENED,
                       " played builds carried it and none of them is a confirmed breach; **not passed** when a confirmed breach carries it "
                       "(evidence about the build, not yet about the block); **thin** below ",
                       MIN_SCREENED, " builds; **not generated** when the search's genome never produced it."));
  lines.push("");
  lines.push(base::cat("Passed ", by(CoverageStatus::passed), ", not passed ", by(CoverageStatus::not_passed), ", thin ", by(CoverageStatus::thin),
                       ", not generated ", by(CoverageStatus::not_generated), " of ", rows.length(), "."));
  lines.push("");
  lines.push("| Block | Status | Builds played | Confirmed | Best rate | Best build | Breaches |");
  lines.push("| --- | --- | ---: | ---: | ---: | --- | ---: |");
  for (const auto& r : rows) {
    lines.push(base::cat("| `", r->block, "` | ", base::str(r->status), " | ", r->screened, " | ", r->confirmed, " | ",
                         r->screened > 0 ? base::toFixed(r->bestRate * 100, 1) + "%" : "—", " | ", !r->bestId.empty() ? "`" + r->bestId + "`" : "—",
                         " | ", r->breaches, " |"));
  }
  lines.push("");
  return lines;
}

}  // namespace cl::league
