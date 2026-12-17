// The yardstick of balance round 2: a population, its table in script play, the stable mixture of that table,
// and a search that tries to beat the mixture. One pass:
//
//   1. table     every member against every other, played by scripts (the ten example scripts with their
//                current purchase orders; builds a search found, played by the generic script)
//   2. mixture   the equilibrium of the table, with its uncertainty from tables drawn again
//   3. search    builds that beat the mixture, found with the fast TypeScript tactic
//   4. confirm   the best of each family of what was found, played by the generic script against the members
//                that carry the mixture
//   5. decide    the best confirmed build joins the population if it beats the mixture clearly; then the next
//                pass. Otherwise, or after the last pass, the procedure ends.
//
// Everything is deterministic and every match is in a journal, so the same command run again continues where
// it stopped and, once finished, prints the same report from the journals alone.

#include "league/meta/loop.h"

#include "league/scriptLeague.h"
#include "sim/math/prng.h"

namespace cl::league {

static base::Array<base::Ref<LuaJob>> tableJobs(base::Ref<MetaOptions> o, base::Array<std::string> types);
static std::string pct(double x, double digits = 0);

base::Ref<MetaOptions> metaDefaults(std::string map, std::string mode, base::Ref<MixtureSearchOptions> search) {
  const bool district = map == "district";
  return base::make<MetaOptions>({
      .map = map,
      .mode = mode,
      .seeds = district ? base::Array<double>{1, 2} : base::Array<double>::filled(20, 0).map([](double, double i) { return i + 1; }),
      .confirmSeeds = district ? base::Array<double>{1, 2} : base::Array<double>{1, 2, 3, 4, 5},
      .verifySeeds = district ? base::Array<double>{3, 4} : base::Array<double>{21, 22, 23, 24, 25, 26, 27, 28, 29, 30},
      .passes = district ? 2.0 : 5.0,
      .join = 0.55,
      .candidates = district ? 3.0 : 5.0,
      .budget = district ? 2500.0 : 4500.0,
      .fieldWeight = 0.01,
      .search = search,
      .searchSeed = 1,
      .bootstrapRounds = 400,
  });
}

/** What a build owns once `budget` Credits are spent in its order (upgrades left out: they come late). */
base::Ref<OwnedAtResult> ownedAt(base::Ref<sim::Preview> preview, base::Ref<bots::BuildSpec> spec, double budget) {
  const auto build = base::make<FamilyOfBuild>({.augments = {}, .programs = {}});
  double price = 0;
  const auto tryStep = [&](base::Fn<void(base::Ref<FamilyOfBuild>)> apply) {
    const auto next = base::make<FamilyOfBuild>({.augments = build->augments.clone(), .programs = build->programs.slice()});
    apply(next);
    const double p = preview->price(base::toJson(next));
    if (p < 0 || p > budget) return false;
    build->augments = next->augments;
    build->programs = next->programs;
    price = p;
    return true;
  };
  bool open = true;
  for (const auto& step : spec->opening) {
    if (step.is<bots::StepReplace>()) continue;
    if (const auto stepProgram = step.tryAs<bots::StepProgram>()) {
      if (build->programs.some([&](base::Ref<sim::ProgramDef> q) { return q->id == stepProgram->program->id; })) continue;
      if (!tryStep([&](base::Ref<FamilyOfBuild> b) { b->programs.push(stepProgram->program); })) {
        open = false;
        break;
      }
    } else if (const auto stepAugment = step.tryAs<bots::StepAugment>();
               stepAugment && !tryStep([&](base::Ref<FamilyOfBuild> b) {
                 b->augments.set(stepAugment->augment, b->augments.get(stepAugment->augment).orElse(0) + 1);
               })) {
      open = false;
      break;
    }
  }
  const auto plan = spec->plans.get(0).orElse({});
  for (double i = 0; open && plan.length() > 0 && i < 200; i++) {
    double total = 0;
    for (const auto& id : build->augments.keys()) total += build->augments[id];
    bool bought = false;
    for (double k = 0; k < plan.length() && !bought; k++) {
      const auto id = plan[base::mod(total + k, plan.length())];
      const auto next = base::make<FamilyOfBuild>({.augments = build->augments.clone(), .programs = build->programs});
      next->augments.set(id, build->augments.get(id).orElse(0) + 1);
      const double p = preview->price(base::toJson(next));
      if (p < 0) continue;
      if (p > budget) {
        open = false;
        break;
      }
      build->augments = next->augments;
      price = p;
      bought = true;
    }
    if (!bought) break;
  }
  return base::make<OwnedAtResult>({.augments = build->augments, .programs = build->programs, .price = price});
}

base::Ref<Family> familyAt(base::Ref<sim::Preview> preview, base::Ref<bots::BuildSpec> spec, double budget) {
  const auto owned = ownedAt(preview, spec, budget);
  return familyOf(preview, base::make<FamilyOfBuild>({.augments = owned->augments, .programs = owned->programs}));
}

/** What every one of the given builds owns at the budget: Augments (lowest level among them) and kinds of Programs. */
base::Ref<CommonPurchasesResult> commonPurchases(base::Ref<sim::Preview> preview, base::Array<base::Ref<bots::BuildSpec>> specs, double budget) {
  const base::Record<double> augments;
  base::Null<base::Array<Kind>> kinds = base::none;
  specs.forEach([&](base::Ref<bots::BuildSpec> spec, double i) {
    const auto owned = ownedAt(preview, spec, budget);
    const base::Set<Kind> mine;
    for (const auto& p : owned->programs)
      if (!isUplink(p))
        for (const auto& k : programKinds(p)) mine.add(k);
    kinds = !kinds ? mine.values().toArray() : (*kinds).filter([&](Kind k) { return mine.has(k); });
    if (i == 0) {
      for (const auto& id : owned->augments.keys()) augments.set(id, owned->augments[id]);
    } else {
      for (const auto& id : augments.keys()) augments.set(id, base::min(augments[id], owned->augments.get(id).orElse(0)));
    }
  });
  for (const auto& id : augments.keys())
    if (augments[id] <= 0) augments.del(id);
  return base::make<CommonPurchasesResult>({.augments = augments, .kinds = kinds.orElse({})});
}

static base::Array<base::Ref<LuaJob>> tableJobs(base::Ref<MetaOptions> o, base::Array<std::string> types) {
  const base::Array<base::Ref<LuaJob>> jobs;
  for (double i = 0; i < types.length(); i++) {
    for (double j = i + 1; j < types.length(); j++) {
      for (const auto& seed : o->seeds) {
        jobs.push(base::make<LuaJob>({{.a = types[i], .b = types[j], .seed = seed}, o->map, o->mode}));
        jobs.push(base::make<LuaJob>({{.a = types[j], .b = types[i], .seed = seed}, o->map, o->mode}));
      }
    }
  }
  return jobs;
}

/** Sum of the weights per family, largest first. */
base::Array<base::Ref<FamilyWeightsResult>> familyWeights(base::Array<base::Ref<Member>> members, base::Array<double> weights) {
  const base::Map<std::string, double> sum;
  members.forEach([&](base::Ref<Member> m, double i) { sum.set(m->family->key, sum.get(m->family->key).orElse(0) + weights[i]); });
  return sum.entries()
      .toArray()
      .map([](std::pair<std::string, double> entry) {
        const auto [key, weight] = entry;
        return base::make<FamilyWeightsResult>({.key = key, .weight = weight});
      })
      .sort([](base::Ref<FamilyWeightsResult> a, base::Ref<FamilyWeightsResult> b) {
        return base::truthyOr(b->weight - a->weight, base::less(a->key, b->key) ? -1 : 1);
      });
}

namespace {

struct RunMetaSupport {
  base::Ref<Member> m;
  double i;
  double w;
};
CL_FIELDS(RunMetaSupport, m, i, w);

struct RunMetaPicked : Found {
  base::Ref<Family> family;
};
CL_FIELDS_EXTENDS(RunMetaPicked, Found, family);

}  // namespace

base::Ref<MetaResult> runMeta(base::Ref<LuaPool> lua, base::Ref<Pool> ts, base::Ref<sim::Preview> preview, base::Array<base::Ref<Member>> start,
                              base::Ref<MetaOptions> o, base::Fn<void(std::string)> log) {
  const auto members = start.slice();
  const BuildBook book;
  for (const auto& m : members)
    if (base::startsWith(m->type, GENERIC_PREFIX)) book.set(m->name, m->build);
  const base::Array<base::Ref<PassReport>> passes;
  const base::Array<base::Ref<SearchAgainstSeeds>> carried;
  for (double pass = 1; pass <= o->passes; pass++) {
    // 1. The table.
    const auto types = members.map([](base::Ref<Member> m) { return m->type; });
    const auto jobs = tableJobs(o, types);
    log(base::cat("pass ", pass, ": table of ", members.length(), " members, ", jobs.length(), " matches"));
    const auto records = lua->run(jobs, book, [&](double done, double total) {
      if (base::mod(done, base::max(1, base::floor(total / 5))) == 0) log(base::cat("  table: ", done, " of ", total));
    });
    const auto cells = tableOf(types, records);
    // 2. The mixture.
    const auto mixture = mixtureOf(cells, sim::createPrng(1000 + pass), o->bootstrapRounds);
    const auto carriers =
        members.filter([&](base::Ref<Member>, double i) { return mixture->weights[i] >= 0.05; }).map([](base::Ref<Member> m) { return m->name; });
    const auto families = familyWeights(members, mixture->weights);
    const auto support =
        members.map([&](base::Ref<Member> m, double i) { return base::make<RunMetaSupport>({.m = m, .i = i, .w = mixture->weights[i]}); })
            .filter([&](base::Ref<RunMetaSupport> x) { return x->w >= o->fieldWeight; });
    const auto common = commonPurchases(
        preview,
        members.filter([&](base::Ref<Member>, double i) { return mixture->weights[i] >= 0.05; }).map([](base::Ref<Member> m) { return m->build; }),
        o->budget);
    log(base::cat(
        "pass ", pass, ": mixture ",
        support.map([](base::Ref<RunMetaSupport> x) { return base::cat(x->m->name, " ", base::toFixed(x->w * 100, 0), " %"); }).join(", ")));
    if (o->tableOnly.orElse(false)) {
      // Table and mixture alone: where the computing time does not reach for a search (said so in the report).
      passes.push(base::make<PassReport>(
          {.pass = pass,
           .members = members.map([](base::Ref<Member> m) {
             return base::make<PassReportMembers>(
                 {.name = m->name, .type = m->type, .origin = m->origin, .family = m->family->key, .kinds = m->family->kinds});
           }),
           .cells = cells,
           .mixture = mixture,
           .carriers = carriers,
           .families =
               families.map([](base::Ref<FamilyWeightsResult> f) { return base::make<PassReportFamilies>({.key = f->key, .weight = f->weight}); }),
           .common = base::make<PassReportCommon>({.augments = common->augments, .kinds = common->kinds}),
           .matches = records.length(),
           .lengthLine = lengthLine(records),
           .problems = problems(records),
           .searched = 0,
           .confirmations = {},
           .joined = base::none,
           .verdict = "no search was run against this mixture"}));
      break;
    }
    // 3. The search against the mixture.
    const auto field = support.map([](base::Ref<RunMetaSupport> x) {
      const auto build = base::make<bots::BuildSpec>(*x->m->build);
      build->name = "field-" + x->m->name;
      build->dodge = true;
      return base::make<Opponent>({.name = "field-" + x->m->name, .build = build, .weight = x->w});
    });
    const auto seeds = members
                           .map([](base::Ref<Member> m) {
                             return base::make<SearchAgainstSeeds>({.origin = "member " + m->name, .genome = genomeOfSpec(m->build)});
                           })
                           .concat(carried);
    const auto found = searchAgainst(ts, preview, sim::createPrng(o->searchSeed * 7919 + pass), base::cat("p", pass), field, seeds, o->search,
                                     [&](double gen, double measured, base::Array<base::Ref<SearchAgainstOnGenerationBest>> best) {
                                       log(base::cat("  search generation ", gen, ": ", measured, " builds; best ",
                                                     best.map([](base::Ref<SearchAgainstOnGenerationBest> b) {
                                                           return base::cat(b->id, " ", base::toFixed(b->rate * 100, 0), " %");
                                                         })
                                                         .join(", ")));
                                     });
    // 4. Families, and the confirmation of the best of each.
    const base::Array<base::Ref<RunMetaPicked>> picked;
    const base::Set<std::string> seenFamily;
    for (const auto& f : found) {
      const auto family = familyAt(preview, f->build, o->budget);
      if (seenFamily.has(family->key)) continue;
      seenFamily.add(family->key);
      picked.push(base::make<RunMetaPicked>({*f, family}));
      if (picked.length() >= o->candidates) break;
    }
    // The search's two best also when they share a family: the family's second build may be the stronger one in script play.
    for (const auto& f : found.slice(0, 2))
      if (!picked.some([&](base::Ref<RunMetaPicked> p) { return p->id == f->id; }))
        picked.push(base::make<RunMetaPicked>({*f, familyAt(preview, f->build, o->budget)}));
    const BuildBook confirmBook = book.clone();
    for (const auto& p : picked) confirmBook.set(p->id, p->build);
    const base::Array<base::Ref<LuaJob>> confirmJobs;
    for (const auto& p : picked) {
      for (const auto& x : support) {
        for (const auto& seed : o->confirmSeeds) {
          confirmJobs.push(base::make<LuaJob>({{.a = GENERIC_PREFIX + p->id, .b = x->m->type, .seed = seed}, o->map, o->mode}));
          confirmJobs.push(base::make<LuaJob>({{.a = x->m->type, .b = GENERIC_PREFIX + p->id, .seed = seed}, o->map, o->mode}));
        }
      }
    }
    log(base::cat("pass ", pass, ": confirmation of ", picked.length(), " builds, ", confirmJobs.length(), " matches"));
    const auto confirmRecords = lua->run(confirmJobs, confirmBook);
    const auto confirmations = picked.map([&](base::Ref<RunMetaPicked> p) {
      const auto type = GENERIC_PREFIX + p->id;
      const auto row = tableOf(base::Array<std::string>{type}.concat(support.map([](base::Ref<RunMetaSupport> x) { return x->m->type; })),
                               confirmRecords.filter([&](base::Ref<MatchRecord> r) { return r->a == type || r->b == type; }))[0]
                           .slice(1);
      const auto r = rateAgainstMixture(row, support.map([](base::Ref<RunMetaSupport> x) { return x->w; }));
      return base::make<Confirmation>({.id = p->id,
                                       .family = p->family->key,
                                       .origin = p->origin,
                                       .searchRate = p->rate,
                                       .rate = r->rate,
                                       .low = r->low,
                                       .high = r->high,
                                       .games = r->games,
                                       .build = p->build});
    });
    confirmations.sort(
        [](base::Ref<Confirmation> a, base::Ref<Confirmation> b) { return base::truthyOr(b->rate - a->rate, base::less(a->id, b->id) ? -1 : 1); });
    // The best of several measured rates is too high by selection. The build that leads the confirmation plays
    // seeds that no selection has seen, and that rate is the one the decision and the report use.
    const auto best = confirmations.get(0);
    base::Null<base::Ref<ConfirmationVerified>> verified = base::none;
    base::Array<base::Ref<MatchRecord>> verifyRecords;
    if (best && o->verifySeeds.length() > 0) {
      const auto type = GENERIC_PREFIX + best->id;
      const base::Array<base::Ref<LuaJob>> verifyJobs;
      for (const auto& x : support) {
        for (const auto& seed : o->verifySeeds) {
          verifyJobs.push(base::make<LuaJob>({{.a = type, .b = x->m->type, .seed = seed}, o->map, o->mode}));
          verifyJobs.push(base::make<LuaJob>({{.a = x->m->type, .b = type, .seed = seed}, o->map, o->mode}));
        }
      }
      log(base::cat("pass ", pass, ": ", best->id, " leads the confirmation with ", base::toFixed(best->rate * 100, 0), " %; ", verifyJobs.length(),
                    " matches on fresh seeds"));
      verifyRecords = lua->run(verifyJobs, confirmBook);
      const auto row =
          tableOf(base::Array<std::string>{type}.concat(support.map([](base::Ref<RunMetaSupport> x) { return x->m->type; })), verifyRecords)[0].slice(
              1);
      const auto rate = rateAgainstMixture(row, support.map([](base::Ref<RunMetaSupport> x) { return x->w; }));
      verified = base::make<ConfirmationVerified>({{.low = rate->low, .high = rate->high}, rate->rate, rate->games});
      best->verified = *verified;
    }
    // 5. The decision.
    const base::Null<base::Ref<ConfirmationVerified>> judged =
        verified ? verified
        : best   ? base::make<ConfirmationVerified>({{.low = best->low, .high = best->high}, best->rate, best->games})
                 : base::Null<base::Ref<ConfirmationVerified>>{base::none};
    base::Null<std::string> joined = base::none;
    std::string verdict;
    const std::string shown =
        judged ? base::cat(base::toFixed(judged->rate * 100, 0), " % (", base::toFixed(judged->low * 100, 0), " to ",
                           base::toFixed(judged->high * 100, 0), " %, ", judged->games, " matches", verified ? " on fresh seeds" : "", ")")
               : "";
    if (!best || !judged)
      verdict = "the search found nothing to confirm";
    else if (judged->rate > o->join && judged->low > 0.5) {
      if (pass < o->passes) {
        joined = base::cat("find-", pass);
        verdict = base::cat(best->id, " beats the mixture clearly: ", shown, ". It joins the population as ", *joined);
      } else
        verdict = base::cat(best->id, " beats the mixture clearly: ", shown, ". This was the last pass, so the mixture is not stable yet");
    } else
      verdict = base::cat("no build beats the mixture clearly: the best of the confirmation, ", best->id, ", wins ", shown);
    log(base::cat("pass ", pass, ": ", verdict));
    passes.push(base::make<PassReport>(
        {.pass = pass,
         .members = members.map([](base::Ref<Member> m) {
           return base::make<PassReportMembers>(
               {.name = m->name, .type = m->type, .origin = m->origin, .family = m->family->key, .kinds = m->family->kinds});
         }),
         .cells = cells,
         .mixture = mixture,
         .carriers = carriers,
         .families =
             families.map([](base::Ref<FamilyWeightsResult> f) { return base::make<PassReportFamilies>({.key = f->key, .weight = f->weight}); }),
         .common = base::make<PassReportCommon>({.augments = common->augments, .kinds = common->kinds}),
         .matches = records.length(),
         .lengthLine = lengthLine(records),
         .problems = problems(records).concat(problems(confirmRecords)).concat(problems(verifyRecords)),
         .searched = found.length(),
         .confirmations = confirmations,
         .joined = joined,
         .verdict = verdict}));
    // What this pass found seeds the next search.
    for (const auto& f : found.slice(0, 6))
      carried.push(base::make<SearchAgainstSeeds>({.origin = base::cat("pass ", pass, ": ", f->id), .genome = f->genome}));
    if (joined == base::none || !best) break;
    const auto build = base::make<bots::BuildSpec>(*best->build);
    build->name = *joined;
    book.set(*joined, build);
    members.push(base::make<Member>({.name = *joined,
                                     .type = GENERIC_PREFIX + *joined,
                                     .build = build,
                                     .origin = base::cat("search, pass ", pass, " (", best->id, ")"),
                                     .family = familyAt(preview, build, o->budget)}));
  }
  return base::make<MetaResult>({.options = o, .passes = passes, .members = members, .book = book});
}

// ---- the report ---------------------------------------------------------------------------------------------

static std::string pct(double x, double digits) {
  return base::toFixed(x * 100, digits) + " %";
}

std::string formatPass(base::Ref<PassReport> p) {
  const base::Array<std::string> lines;
  lines.push(base::cat("Pass ", p->pass, ": ", p->members.length(), " members, ", p->matches, " matches in script play"));
  lines.push(base::Array<std::string>{base::padEnd("member", 12), base::padEnd("family", 34), base::padStart("weight", 7),
                                      base::padStart("5 to 95 %", 12), base::padStart("in mix", 7), base::padStart("vs mix", 7), "  origin"}
                 .join(" "));
  const auto order = p->members.map([](base::Ref<PassReportMembers>, double i) { return i; }).sort([&](double a, double b) {
    return base::truthyOr(p->mixture->weights[b] - p->mixture->weights[a], a - b);
  });
  for (const auto& i : order) {
    const auto m = p->members[i];
    lines.push(base::Array<std::string>{
        base::padEnd(m->name, 12), base::padEnd(m->family, 34), base::padStart(pct(p->mixture->weights[i]), 7),
        base::padStart(base::cat(base::toFixed(p->mixture->low[i] * 100, 0), " to ", base::toFixed(p->mixture->high[i] * 100, 0), " %"), 12),
        base::padStart(pct(p->mixture->present[i]), 7), base::padStart(pct(p->mixture->against[i]), 7), "  " + m->origin}
                   .join(" "));
  }
  lines.push("");
  lines.push(
      "weight: share in the stable mixture of the measured table. 5 to 95 %: the same over tables drawn again from the measured rates. in mix: share "
      "of those tables in which the member weighs 5 % or more. vs mix: the member's rate against the mixture (50 % for the members that carry it).");
  lines.push(base::cat("members with 5 % or more: ", p->carriers.length(), " (", p->carriers.join(", "), ")"));
  const auto fams = p->families.filter([](base::Ref<PassReportFamilies> f) { return f->weight >= 0.05; });
  lines.push(base::cat("families with 5 % or more: ", fams.length(), " (",
                       fams.map([](base::Ref<PassReportFamilies> f) { return base::cat(f->key, " ", pct(f->weight)); }).join("; "), ")"));
  const auto common = p->common->augments.keys()
                          .sort()
                          .map([&](std::string id) { return base::cat(id, " level ", p->common->augments[id]); })
                          .concat(p->common->kinds.map([](Kind k) { return base::cat("a Program of the kind \"", base::str(k), "\""); }));
  lines.push(base::cat("owned by every member with 5 % or more, at the budget: ", common.length() > 0 ? common.join(", ") : "nothing"));
  lines.push(base::cat("best member against the mixture on tables drawn again: ", pct(p->mixture->bestAgainst->median, 1), " (",
                       pct(p->mixture->bestAgainst->low, 1), " to ", pct(p->mixture->bestAgainst->high, 1),
                       "): how far the measured mixture may be off"));
  lines.push(p->lengthLine);
  lines.push(p->problems.length() == 0 ? "every match ended, no script was halted" : base::cat(p->problems.length(), " PROBLEMS:"));
  for (const auto& b : p->problems) lines.push("  " + b);
  lines.push("");
  lines.push(base::cat("Search against the mixture: ", p->searched,
                       " finalists; confirmed in script play (generic script against the members with weight):"));
  lines.push(base::Array<std::string>{base::padEnd("build", 10), base::padEnd("family", 34), base::padStart("search", 7), base::padStart("script", 7),
                                      base::padStart("95 % interval", 14), base::padStart("matches", 8), "  origin"}
                 .join(" "));
  for (const auto& c : p->confirmations) {
    lines.push(base::Array<std::string>{base::padEnd(c->id, 10), base::padEnd(c->family, 34), base::padStart(pct(c->searchRate), 7),
                                        base::padStart(pct(c->rate), 7),
                                        base::padStart(base::cat(base::toFixed(c->low * 100, 0), " to ", base::toFixed(c->high * 100, 0), " %"), 14),
                                        base::padStart(base::str(c->games), 8), "  " + c->origin}
                   .join(" "));
    if (c->verified)
      lines.push(
          base::cat(base::padEnd("", 10), " ", base::padEnd("  the same build on fresh seeds", 34), " ", base::padStart("", 7), " ",
                    base::padStart(pct(c->verified->rate), 7), " ",
                    base::padStart(base::cat(base::toFixed(c->verified->low * 100, 0), " to ", base::toFixed(c->verified->high * 100, 0), " %"), 14),
                    " ", base::padStart(base::str(c->verified->games), 8)));
  }
  lines.push(
      "search: rate against the mixture with the TypeScript tactic. script: the same build played by the generic script against the members with "
      "weight. The leader of that list is the best of several measurements, so it plays fresh seeds, and that second rate is the one that counts.");
  lines.push(p->verdict);
  return lines.join("\n");
}

/** The table of rates of one pass: rows against columns, in percent. */
std::string formatTableOf(base::Ref<PassReport> p) {
  const auto names = p->members.map([](base::Ref<PassReportMembers> m) { return m->name; });
  const base::Array<std::string> lines{base::Array<std::string>{base::padEnd("", 12)}
                                           .concat(names.map([](std::string n) { return base::padStart(base::slice(n, 0, 7), 7); }))
                                           .join(" ")};
  p->cells.forEach([&](base::Array<base::Ref<Cell>> row, double i) {
    lines.push(base::Array<std::string>{base::padEnd(names[i], 12)}
                   .concat(row.map([&](base::Ref<Cell> c, double j) {
                     return base::padStart(i == j ? "-" : c->games == 0 ? "" : base::toFixed((c->wins / c->games) * 100, 0), 7);
                   }))
                   .join(" "));
  });
  return lines.join("\n");
}

std::string formatMeta(base::Ref<MetaResult> r) {
  const auto o = r->options;
  const base::Array<std::string> out;
  out.push(base::cat(o->map, " ", o->mode, ": population, table, stable mixture, search against the mixture"));
  out.push(base::cat("table seeds ", o->seeds.length() > 0 ? base::str(o->seeds[0]) : "undefined", " to ",
                     o->seeds.length() > 0 ? base::str(o->seeds[o->seeds.length() - 1]) : "undefined", " with swapped sides (", o->seeds.length() * 2,
                     " matches per pair), confirmation seeds ", o->confirmSeeds.length() > 0 ? base::str(o->confirmSeeds[0]) : "undefined", " to ",
                     o->confirmSeeds.length() > 0 ? base::str(o->confirmSeeds[o->confirmSeeds.length() - 1]) : "undefined", ", families read at ",
                     o->budget, " Credits"));
  out.push("");
  for (const auto& p : r->passes) {
    out.push(formatPass(p));
    out.push("");
  }
  const auto last = r->passes[r->passes.length() - 1];
  out.push("Rates of the last table, row against column, in percent:");
  out.push(formatTableOf(last));
  out.push("");
  const auto best = last->confirmations.get(0);
  const auto fams = last->families.filter([](base::Ref<PassReportFamilies> f) { return f->weight >= 0.05; });
  out.push("Result");
  out.push(base::cat("  ways to play with weight: ", last->carriers.length(), " members in ", fams.length(), " families (",
                     fams.map([](base::Ref<PassReportFamilies> f) { return f->key; }).join("; "), ")"));
  const base::Null<base::Ref<ConfirmationVerified>> judged =
      best ? (best->verified ? *best->verified : base::make<ConfirmationVerified>({{.low = best->low, .high = best->high}, best->rate, best->games}))
           : base::Null<base::Ref<ConfirmationVerified>>{base::none};
  out.push(base::cat("  highest rate of a build the search found against the final mixture, in script play",
                     best && best->verified ? " on fresh seeds" : "", ": ",
                     best && judged ? base::cat(pct(judged->rate), " (", pct(judged->low), " to ", pct(judged->high), ", ", judged->games,
                                                " matches, ", best->id, ", ", best->family, ")")
                                    : "none"));
  out.push(base::cat("  ", last->joined == base::none ? "the population is as the last pass left it" : "the last pass still added a build",
                     "; passes run: ", r->passes.length(), " of ", o->passes));
  return out.join("\n");
}

}  // namespace cl::league
