// The league's build comparison: every build against every other over many seeds, each pairing played with the
// sides swapped, so that neither the map side nor the seed's persona decides. The result is a table of win
// rates next to the price of each build at fixed match times: a build that wins more than its price says is a
// price error to look at (docs/architecture.md, section 8).
#include "league/compare.h"

#include <tuple>

#include "bots/builds.h"
#include "league/content.h"
#include "league/match.h"

namespace cl::league {

static base::Array<base::Ref<BotSpec>> team(base::Ref<MatchContent> content, std::string build);
static std::string pct(double x);

namespace {
struct Tally {
  double matches;
  double wins;
  base::Array<double> priceSum;
  base::Array<double> priceN;
  double kills;
  double deaths;
  double casts;
  double players;
  double minutes;
};
CL_FIELDS(Tally, matches, wins, priceSum, priceN, kills, deaths, casts, players, minutes);
}  // namespace

/** A team of one build: every seat plays it, on the lanes of the mode's default roster. */
static base::Array<base::Ref<BotSpec>> team(base::Ref<MatchContent> content, std::string build) {
  return content->mode->defaultBots.orElse({}).map(
      [&](base::Ref<sim::ModeDataDefaultBots> d) { return base::make<BotSpec>({.type = build, .lane = d->lane}); });
}

base::Ref<CompareResult> compareBuilds(base::Ref<MatchContent> content, base::Ref<CompareOptions> options) {
  const auto names = options->builds.has() ? *options->builds : bots::BUILD_NAMES();
  const auto sampleMinutes = options->sampleMinutes.orElse({3, 6, 9, 12});
  const base::Record<base::Ref<Tally>> tally;
  for (const auto& n : names) {
    tally.set(n, base::make<Tally>({.matches = 0,
                                    .wins = 0,
                                    .priceSum = sampleMinutes.map([&](double) { return 0.0; }),
                                    .priceN = sampleMinutes.map([&](double) { return 0.0; }),
                                    .kills = 0,
                                    .deaths = 0,
                                    .casts = 0,
                                    .players = 0,
                                    .minutes = 0}));
  }
  const base::Array<base::Ref<PairResult>> pairs;
  const double total = ((names.length() * (names.length() - 1)) / 2) * options->seeds.length() * 2;
  double done = 0;
  double unfinished = 0;
  double gameMinutes = 0;
  double wallSeconds = 0;
  double shortest = base::Infinity;
  double longest = 0;
  const double teamSize = content->mode->teamSize;
  for (double i = 0; i < names.length(); i++) {
    for (double j = i + 1; j < names.length(); j++) {
      const auto pair = base::make<PairResult>({.a = names[i], .b = names[j], .winsA = 0, .winsB = 0, .other = 0});
      for (const auto& seed : options->seeds) {
        for (const auto& swapped : base::Array<bool>{false, true}) {
          const auto onA = swapped ? names[j] : names[i];
          const auto onB = swapped ? names[i] : names[j];
          const auto runMatchResult = runMatch(content, base::make<MatchOptions>({.seed = seed,
                                                                                  .roster = team(content, onA),
                                                                                  .rosterB = team(content, onB),
                                                                                  .maxMinutes = options->maxMinutes.orElse(60),
                                                                                  .sampleMinutes = sampleMinutes}));
          const base::Ref<MatchSummary> summary = runMatchResult->summary;
          done++;
          const double minutes = summary->durationSeconds / 60;
          gameMinutes += minutes;
          wallSeconds += summary->wallSeconds;
          shortest = base::min(shortest, minutes);
          longest = base::max(longest, minutes);
          if (!summary->finished) unfinished++;
          const base::Null<std::string> winner = summary->winner == "A"   ? base::Null<std::string>(onA)
                                                 : summary->winner == "B" ? base::Null<std::string>(onB)
                                                                          : base::none;
          if (winner == pair->a)
            pair->winsA++;
          else if (winner == pair->b)
            pair->winsB++;
          else
            pair->other++;
          for (const auto& [build, first] : base::Array<std::tuple<std::string, double>>{{onA, 0}, {onB, teamSize}}) {
            const auto t = tally[build];
            t->matches++;
            t->minutes += minutes;
            if (winner == build) t->wins++;
            for (double seat = first; seat < first + teamSize; seat++) {
              const auto p = summary->players[seat];
              t->kills += p->kills;
              t->deaths += p->deaths;
              t->casts += p->casts;
              t->players++;
              for (double k = 0; k < summary->priceSamples.length(); k++) {
                t->priceSum.set(k, t->priceSum[k] + summary->priceSamples[k]->prices[seat]);
                t->priceN.set(k, t->priceN[k] + 1);
              }
            }
          }
          if (options->onMatch.has()) (*options->onMatch)(done, total);
        }
      }
      pairs.push(pair);
    }
  }
  const auto builds = names.map([&](std::string name) {
    const auto t = tally[name];
    return base::make<BuildResult>({.name = name,
                                    .matches = t->matches,
                                    .wins = t->wins,
                                    .winRate = t->matches > 0 ? t->wins / t->matches : 0,
                                    .priceAt = t->priceSum.map([&](double s, double k) { return t->priceN[k] > 0 ? s / t->priceN[k] : 0; }),
                                    .kills = t->players > 0 ? t->kills / t->players : 0,
                                    .deaths = t->players > 0 ? t->deaths / t->players : 0,
                                    .casts = t->players > 0 ? t->casts / t->players : 0,
                                    .minutes = t->matches > 0 ? t->minutes / t->matches : 0});
  });
  return base::make<CompareResult>({.mode = content->modeId,
                                    .map = content->mapId,
                                    .seeds = options->seeds,
                                    .sampleMinutes = sampleMinutes,
                                    .builds = builds,
                                    .pairs = pairs,
                                    .matches = done,
                                    .unfinished = unfinished,
                                    .gameMinutes = gameMinutes,
                                    .wallSeconds = wallSeconds,
                                    .shortest = shortest,
                                    .longest = longest});
}

static std::string pct(double x) {
  return base::padStart(base::toFixed(x * 100, 0), 3) + " %";
}

/** The comparison as text: one row per build, then the matrix of pairings. */
std::string formatComparison(base::Ref<CompareResult> r) {
  const base::Array<std::string> lines;
  const double perPair = r->seeds.length() * 2;
  lines.push(base::cat(r->map, " ", r->mode, ": ", r->builds.length(), " builds, ", r->seeds.length(), " seeds, sides swapped: ", perPair,
                       " matches per pairing, ", r->matches, " in all"));
  lines.push(
      base::cat("match length ", base::toFixed(r->shortest, 1), " to ", base::toFixed(r->longest, 1), " minutes, ", r->unfinished, " unfinished; ") +
      base::cat(base::toFixed(r->gameMinutes, 0), " game minutes in ", base::toFixed(r->wallSeconds, 0), " s (",
                base::toFixed(r->gameMinutes / base::max(1e-9, r->wallSeconds), 1), " game minutes per second)"));
  lines.push("");
  const auto head = base::Array<std::string>{base::padEnd("build", 9), base::padStart("wins", 9), base::padStart("rate", 6)}
                        .concat(r->sampleMinutes.map([&](double m) { return base::padStart(base::cat("P@", m, "min"), 8); }))
                        .concat({base::padStart("K", 5), base::padStart("D", 5), base::padStart("casts", 6), base::padStart("min", 5)});
  lines.push(head.join(" "));
  for (const auto& b : r->builds) {
    const auto row =
        base::Array<std::string>{base::padEnd(b->name, 9), base::padStart(base::cat(b->wins, "/", b->matches), 9), base::padStart(pct(b->winRate), 6)}
            .concat(b->priceAt.map([&](double p) { return base::padStart(base::toFixed(p, 0), 8); }))
            .concat({base::padStart(base::toFixed(b->kills, 1), 5), base::padStart(base::toFixed(b->deaths, 1), 5),
                     base::padStart(base::toFixed(b->casts, 0), 6), base::padStart(base::toFixed(b->minutes, 1), 5)});
    lines.push(row.join(" "));
  }
  lines.push("");
  lines.push("wins of the row's build against the column's build, in percent of their matches:");
  lines.push(base::Array<std::string>{base::padEnd("", 9)}
                 .concat(r->builds.map([&](base::Ref<BuildResult> b) { return base::padStart(base::slice(b->name, 0, 8), 8); }))
                 .join(" "));
  for (const auto& row : r->builds) {
    const base::Array<std::string> cells{base::padEnd(row->name, 9)};
    for (const auto& col : r->builds) {
      if (row->name == col->name) {
        cells.push(base::padStart("-", 8));
        continue;
      }
      const auto p = r->pairs.find(
          [&](base::Ref<PairResult> x) { return (x->a == row->name && x->b == col->name) || (x->a == col->name && x->b == row->name); });
      if (!p) {
        cells.push(base::padStart("", 8));
        continue;
      }
      const double wins = p->a == row->name ? p->winsA : p->winsB;
      cells.push(base::padStart(base::toFixed((wins / perPair) * 100, 0), 8));
    }
    lines.push(cells.join(" "));
  }
  return lines.join("\n");
}

/**
 * Builds whose win rate is out of line with their price: more than `margin` away from one half. With equal
 * Credits every build spends about the same, so a build that wins far more than half of its matches gets more
 * for its Credits than the others; one that wins far fewer gets less.
 */
base::Array<base::Ref<OutliersResult>> outliers(base::Ref<CompareResult> r, double margin) {
  const base::Array<base::Ref<OutliersResult>> out;
  for (const auto& b : r->builds) {
    if (b->winRate >= 0.5 + margin)
      out.push(base::make<OutliersResult>(
          {.name = b->name, .winRate = b->winRate, .verdict = "wins more than its price says: underpriced, or played better than the others"}));
    else if (b->winRate <= 0.5 - margin)
      out.push(base::make<OutliersResult>(
          {.name = b->name, .winRate = b->winRate, .verdict = "wins less than its price says: overpriced, or played worse than the others"}));
  }
  return out;
}

}  // namespace cl::league
