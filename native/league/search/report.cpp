// What a search found, in the terms of the price function.
//
//   expectation   With equal prices a build should win half of its matches. Builds do not spend exactly the
//                 same at every moment, so one slope is fitted over all matches: P(win) = sigmoid(slope x
//                 log(price ratio)). A build's expectation is the mean of that over its matches.
//   excess        win rate minus expectation. Far above zero: the build gets more than it pays for.
//   price terms   Every build is priced at a fixed budget (what its purchase order owns once that many Credits
//                 are spent) and its breakdown is turned into shares: how much of the price is the stun, the
//                 attack stat, the damage on Drones, and so on. Across all builds a term that goes with a
//                 positive excess looks too cheap, one that goes with a negative excess too dear.
//   blocks        For every block: in how many builds it sits, and how many of those are clearly above or
//                 clearly below their expectation.
#include "league/search/report.h"

#include "base/inexact.h"
#include "league/search/stats.h"

namespace cl::league {

static base::Array<std::string> blocksOnPath(base::Ref<sim::ProgramDef> def, std::string path);
static std::string shortTerm(std::string term);
static std::string pct(double x, bool signed_ = false);
static base::Array<std::string> findingLines(base::Ref<Finding> f, double rank);

/** Follows a breakdown path (root.do[0].onHit[1]) through a definition and returns the blocks on the way. */
static base::Array<std::string> blocksOnPath(base::Ref<sim::ProgramDef> def, std::string path) {
  const base::Array<std::string> out;
  base::Json node = def->root;
  const auto parts = base::split(path, ".");
  for (double i = 1; i < parts.length() && !node.isNull() && node.typeOf() == "object"; i++) {
    const auto m = base::RegExp(R"(^([A-Za-z]+)(?:\[(\d+)\])?$)").exec(parts[i]);
    if (!m) break;
    base::Json next = node.isObject() ? node[*(*m)[1]] : base::Json{};
    if ((*m)[2].has() && next.isArray())
      next = next[base::toNumber(*(*m)[2])];
    else if (next.isArray())
      next = next[0];
    node = next;
    if (node.isObject() && node["block"].isString()) out.push(node["block"].asString());
  }
  return out;
}

static std::string shortTerm(std::string term) {
  const auto t = base::replace(term, " (always on)", "");
  if (t == "value") return "";
  const double colon = base::indexOf(t, ":");
  return colon > 0 ? base::slice(t, 0, colon) : t;
}

/**
 * Shares of a build's price by term. Program lines are named by block and term ("cc.stun", "dmg.direct on
 * Drones and camps", "wld.zone control synergy"); lines of the build as a whole by their term ("attack").
 * A second family names the delivery an effect is priced under ("via del.line"), because the price of an effect
 * is mostly its delivery weight.
 */
base::Record<double> termShares(base::Ref<sim::PriceBreakdown> b, base::Array<base::Ref<sim::ProgramDef>> programs) {
  const base::Record<double> out;
  const double total = base::max(1, b->total);
  const auto add = [&](std::string name, double credits) {
    out.set(name, out.get(name).orElse(0) + credits / total);
  };
  for (const auto& l : b->lines)
    if (l->program == "") add(l->term, l->credits);
  for (const auto& p : b->programs) {
    const auto def = programs.find([&](base::Ref<sim::ProgramDef> d) { return d->id == p->id; });
    for (const auto& l : p->lines) {
      if (p->id == "uplink") {
        add("uplink", l->credits);
        continue;
      }
      const auto term = shortTerm(l->term);
      add(term == "" ? l->block : base::cat(l->block, " ", term), l->credits);
      if (!def || l->credits <= 0) continue;
      const auto chain = blocksOnPath(*def, l->path);
      const auto carrier = chain.find(
          [&](std::string id) { return base::startsWith(id, "del.") || base::startsWith(id, "trg.") || id == "wld.zone" || id == "wld.trap"; });
      if (carrier.has() && *carrier != l->block) add(base::cat("via ", *carrier), l->credits);
    }
  }
  return out;
}

/** Turns evaluated genomes into the report. */
base::Ref<Report> analyseEntries(base::Array<base::Ref<Entry>> entries, base::Ref<sim::Preview> preview, base::Ref<AnalyseOptions> o) {
  const base::Array<double> xs;
  const base::Array<double> ys;
  for (const auto& e : entries) {
    for (const auto& r : e->evaluation->records) {
      xs.push(r->logRatio);
      ys.push(r->result);
    }
  }
  const double slope = fitPriceSlope(xs, ys);
  const base::Array<base::Ref<Finding>> findings;
  for (const auto& e : entries) {
    const auto ev = e->evaluation;
    double expected = 0;
    for (const auto& r : ev->records) expected += sigmoid(slope * r->logRatio);
    expected = ev->records.length() > 0 ? expected / ev->records.length() : 0.5;
    const auto ci = wilson(ev->wins, ev->games, o->z);
    const auto at = buildAt(e->genome, o->budget, preview);
    const auto explained = preview->explain(base::JsonObject{{"augments", base::toJson(at->augments)}, {"programs", base::toJson(at->programs)}});
    const auto shares = explained.is<sim::BuildProblem>() ? base::Record<double>{} : termShares(explained.as<sim::PriceBreakdown>(), at->programs);
    findings.push(base::make<Finding>({
        .id = e->id,
        .origin = e->origin,
        .generation = e->generation,
        .games = ev->games,
        .rate = ev->rate,
        .low = ci->low,
        .high = ci->high,
        .expected = expected,
        .excess = ev->rate - expected,
        .excessLow = ci->low - expected,
        .excessHigh = ci->high - expected,
        .price = at->price,
        .priceAt = ev->priceAt,
        .shares = shares,
        .blocks = blocksOf(e->genome),
        .casts = ev->casts,
        .kills = ev->kills,
        .deaths = ev->deaths,
        .minutes = ev->minutes,
        .suspects = {},
        .description = describeGenome(e->genome),
    }));
  }

  // Terms: one column per term that at least three builds have.
  const base::Record<double> count;
  for (const auto& f : findings)
    for (const auto& t : f->shares.keys())
      if (f->shares[t] != 0) count.set(t, count.get(t).orElse(0) + 1);
  const auto names = count.keys().filter([&](std::string t) { return count[t] >= 3; }).sort();
  const auto X = findings.map([&](base::Ref<Finding> f) { return names.map([&](std::string t) { return f->shares.get(t).orElse(0); }); });
  const auto y = findings.map([&](base::Ref<Finding> f) { return f->excess; });
  const auto w = findings.map([&](base::Ref<Finding> f) { return f->games; });
  // The ridge is the weight of a few typical builds: a term that only three builds carry cannot get a wild value.
  const double meanGames = w.length() > 0 ? w.reduce([&](double a, double b) { return a + b; }, 0.0) / w.length() : 1;
  const auto coef = names.length() > 0 ? ridge(X, y, w, meanGames * 0.5) : base::Array<double>{};
  const auto terms = names.map([&](std::string term, double k) {
    double shareSum = 0;
    double weight = 0;
    double weighted = 0;
    for (const auto& f : findings) {
      const double s = f->shares.get(term).orElse(0);
      if (s == 0) continue;
      shareSum += s;
      weight += base::abs(s) * f->games;
      weighted += base::abs(s) * f->games * f->excess;
    }
    const double c = coef[k];
    const bool agree = weight > 0 && (weighted / weight) * c > 0;
    const auto verdict =
        count[term] >= 5 && agree && base::abs(c) >= 0.3 ? (c > 0 ? TermRowVerdict::too_cheap : TermRowVerdict::too_dear) : TermRowVerdict::empty;
    return base::make<TermRow>({.term = term,
                                .builds = count[term],
                                .meanShare = shareSum / count[term],
                                .weightedExcess = weight > 0 ? weighted / weight : 0,
                                .coefficient = c,
                                .verdict = verdict});
  });
  terms.sort([&](base::Ref<TermRow> a, base::Ref<TermRow> b) { return b->coefficient - a->coefficient; });
  const base::Record<double> trend;
  for (const auto& t : terms) trend.set(t->term, t->coefficient);
  for (const auto& f : findings) {
    const base::Array<base::Ref<Suspect>> s;
    for (const auto& t : f->shares.keys()) {
      if (!trend.has(t) || f->shares[t] <= 0.02) continue;
      // For a strong build the suspects are its terms with a positive trend, for a weak one those with a negative.
      if ((f->excess >= 0 && trend[t] > 0) || (f->excess < 0 && trend[t] < 0))
        s.push(base::make<Suspect>({.term = t, .share = f->shares[t], .trend = trend[t]}));
    }
    s.sort([&](base::Ref<Suspect> a, base::Ref<Suspect> b) { return base::abs(b->share * b->trend) - base::abs(a->share * a->trend); });
    f->suspects = s.slice(0, 4);
  }

  const base::Record<base::Ref<BlockRow>> blockStats;
  for (const auto& f : findings) {
    for (const auto& id : f->blocks) {
      if (!blockStats.has(id)) blockStats.set(id, base::make<BlockRow>({.block = id, .builds = 0, .strong = 0, .weak = 0, .meanExcess = 0}));
      const auto row = blockStats[id];
      row->builds++;
      row->meanExcess += f->excess;
      if (f->excessLow > o->margin) row->strong++;
      if (f->excessHigh < -o->margin) row->weak++;
    }
  }
  const auto blocks = blockStats.keys().sort().map([&](std::string id) {
    const auto copy = base::make<BlockRow>(*blockStats[id]);
    copy->meanExcess = blockStats[id]->meanExcess / blockStats[id]->builds;
    return copy;
  });
  findings.sort([&](base::Ref<Finding> a, base::Ref<Finding> b) { return base::truthyOr(b->excess - a->excess, base::less(a->id, b->id) ? -1 : 1); });
  return base::make<Report>(
      {.slope = slope, .budget = o->budget, .margin = o->margin, .matches = xs.length(), .findings = findings, .terms = terms, .blocks = blocks});
}

static std::string pct(double x, bool signed_) {
  const auto v = base::toFixed(x * 100, 0);
  return (signed_ && x >= 0 ? "+" : "") + v + " %";
}

static base::Array<std::string> findingLines(base::Ref<Finding> f, double rank) {
  const base::Array<std::string> lines;
  lines.push(base::cat(base::padStart(base::str(rank), 3), ". ", f->id, "  ", pct(f->rate), " of ", f->games, " (", pct(f->low), " to ", pct(f->high),
                       "), expected ", pct(f->expected), ", excess ", pct(f->excess, true), "; P(E) ", f->price, " at the budget; ", f->origin));
  lines.push(f->description);
  const auto top = f->shares.keys()
                       .filter([&](std::string t) { return base::abs(f->shares[t]) >= 0.03; })
                       .sort([&](std::string a, std::string b) { return f->shares[b] - f->shares[a]; })
                       .slice(0, 8)
                       .map([&](std::string t) { return base::cat(t, " ", pct(f->shares[t])); });
  lines.push(base::cat("     per match: ", base::toFixed(f->casts, 0), " casts, ", base::toFixed(f->kills, 1), " kills, ",
                       base::toFixed(f->deaths, 1), " deaths, ", base::toFixed(f->minutes, 1), " minutes; P(E) in play ",
                       f->priceAt.map([&](double p) { return base::toFixed(p, 0); }).join(" / ")));
  lines.push(base::cat("     price: ", top.join(", ")));
  if (f->suspects.length() > 0)
    lines.push(base::cat("     ", f->excess >= 0 ? "looks too cheap" : "looks too dear", ": ",
                         f->suspects
                             .map([&](base::Ref<Suspect> s) {
                               return base::cat(s->term, " (", pct(s->share), " of the price, trend ", s->trend >= 0 ? "+" : "",
                                                base::toFixed(s->trend, 2), ")");
                             })
                             .join(", ")));
  return lines;
}

/** The report as text: ranking from both ends, terms, blocks. */
std::string formatReport(base::Ref<Report> r, double top) {
  const base::Array<std::string> lines;
  lines.push(base::cat(r->findings.length(), " builds, ", r->matches,
                       " matches. Slope of winning against the price ratio: ", base::toFixed(r->slope, 2),
                       " (a build that has spent 10 % more is expected to win ", pct(sigmoid(r->slope * base::inexact::log(1.1))), ")."));
  lines.push(base::cat("Breakdowns are taken at a budget of ", r->budget,
                       " Credits. \"Strong\" and \"weak\" mean: the whole interval lies more than ", pct(r->margin),
                       " above or below the expectation."));
  lines.push("");
  lines.push(base::cat("== The ", base::min(top, r->findings.length()), " builds that win most above what their price lets expect"));
  r->findings.slice(0, top).forEach([&](base::Ref<Finding> f, double i) {
    for (const auto& line : findingLines(f, i + 1)) lines.push(line);
  });
  lines.push("");
  lines.push(base::cat("== The ", base::min(top, r->findings.length()), " builds that win least"));
  r->findings.slice(-top).reverse().forEach([&](base::Ref<Finding> f, double i) {
    for (const auto& line : findingLines(f, i + 1)) lines.push(line);
  });
  lines.push("");
  lines.push("== Price terms: excess that goes with a term's share of the price (positive: too cheap, negative: too dear)");
  lines.push(base::Array<std::string>{base::padEnd("term", 44), base::padStart("builds", 6), base::padStart("share", 7), base::padStart("excess", 8),
                                      base::padStart("trend", 7), " verdict"}
                 .join(" "));
  for (const auto& t : r->terms)
    lines.push(base::Array<std::string>{base::padEnd(t->term, 44), base::padStart(base::str(t->builds), 6), base::padStart(pct(t->meanShare), 7),
                                        base::padStart(pct(t->weightedExcess, true), 8),
                                        base::padStart((t->coefficient >= 0 ? "+" : "") + base::toFixed(t->coefficient, 2), 7),
                                        " " + base::str(t->verdict)}
                   .join(" "));
  lines.push("");
  lines.push("== Blocks: in how many builds, how many of them clearly strong, how many clearly weak");
  lines.push(base::Array<std::string>{base::padEnd("block", 22), base::padStart("builds", 6), base::padStart("strong", 7), base::padStart("weak", 6),
                                      base::padStart("mean excess", 12)}
                 .join(" "));
  for (const auto& b : r->blocks)
    lines.push(base::Array<std::string>{base::padEnd(b->block, 22), base::padStart(base::str(b->builds), 6), base::padStart(base::str(b->strong), 7),
                                        base::padStart(base::str(b->weak), 6), base::padStart(pct(b->meanExcess, true), 12)}
                   .join(" "));
  return lines.join("\n");
}

}  // namespace cl::league
