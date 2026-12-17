// What the records of a league run say about the neutral objectives (M5): how often each was taken, how often
// the team that got more of one won, how that depends on the Credit lead the team had anyway, and how often a
// team that was behind came back. Everything here is counted from `MatchRecord.objectives`.
//
// These are correlations within matches of scripts. A team that is ahead takes more objectives and wins more
// often for both reasons; the tables therefore set every take against the win rate that the same lead at the
// same match time has across all matches of the run ("reference").
#include "league/objectiveStats.h"

#include "league/match.h"
#include "league/scriptLeague.h"
#include "league/search/stats.h"

namespace cl::league {

static std::string pct(double x);
static std::string rateLine(double wins, double n);
static double won(base::Ref<MatchRecord> r, double team);
static double bucket(double lead);
static base::Array<std::string> BUCKETS();
static base::Array<base::Array<base::Array<double>>> reference(base::Array<base::Ref<MatchRecord>> records);
static std::tuple<double, double, double> moreWins(base::Array<base::Ref<MatchRecord>> records,
                                                   base::Fn<double(base::Ref<MatchRecord>, double)> value);

static std::string pct(double x) {
  return base::padStart(base::toFixed(x * 100, 0), 3) + " %";
}

static std::string rateLine(double wins, double n) {
  if (n == 0) return "      -";
  const auto ci = wilson(wins, n);
  return base::cat(base::padStart(base::str(wins), 4), "/", base::padEnd(base::str(n), 4), " ", pct(wins / n), " (", base::toFixed(ci->low * 100, 0),
                   " to ", base::toFixed(ci->high * 100, 0), " %)");
}

/** 1 if team (0 or 1) won, 0.5 for a draw or an unfinished match, else 0. */
static double won(base::Ref<MatchRecord> r, double team) {
  if (r->winner.has() && *r->winner == (team == 0 ? "A" : "B")) return 1;
  if (r->winner.has() && *r->winner == (team == 0 ? "B" : "A")) return 0;
  return 0.5;
}

static double bucket(double lead) {
  return lead < -LEVEL_BAND ? 0 : lead > LEVEL_BAND ? 2 : 1;
}

static base::Array<std::string> BUCKETS() {
  static thread_local const base::Array<std::string> value = {base::cat("behind by more than ", LEVEL_BAND), base::cat("within ", LEVEL_BAND),
                                                              base::cat("ahead by more than ", LEVEL_BAND)};
  return value;
}

/**
 * Win rate of a team by its lead at a full minute, over both teams of every match: reference[minute][bucket] =
 * [wins, games]. Minute 1 is index 0.
 */
static base::Array<base::Array<base::Array<double>>> reference(base::Array<base::Ref<MatchRecord>> records) {
  const base::Array<base::Array<base::Array<double>>> out = {};
  for (const auto& r : records) {
    const auto leads = r->objectives ? (*r->objectives)->leadByMinute : base::Array<double>{};
    for (double m = 0; m < leads.length(); m++) {
      while (out.length() <= m) out.push({{0, 0}, {0, 0}, {0, 0}});
      for (const double team : base::Array<double>{0, 1}) {
        const auto b = bucket(team == 0 ? leads[m] : -leads[m]);
        out[m][b].set(0, out[m][b][0] + won(r, team));
        out[m][b].set(1, out[m][b][1] + 1);
      }
    }
  }
  return out;
}

/** The team with more of something won this often, over the matches in which the teams differ. */
static std::tuple<double, double, double> moreWins(base::Array<base::Ref<MatchRecord>> records,
                                                   base::Fn<double(base::Ref<MatchRecord>, double)> value) {
  double wins = 0;
  double n = 0;
  double level = 0;
  for (const auto& r : records) {
    const auto a = value(r, 0);
    const auto b = value(r, 1);
    if (a == b) {
      level++;
      continue;
    }
    n++;
    wins += won(r, a > b ? 0 : 1);
  }
  return {wins, n, level};
}

/** The report as text. Records without objective data (from before M5) are left out and counted. */
std::string formatObjectives(base::Array<base::Ref<MatchRecord>> records) {
  const auto withData = records.filter([&](base::Ref<MatchRecord> r) { return r->objectives.has(); });
  const base::Array<std::string> lines = {};
  if (withData.length() == 0) return "no match of these records carries objective data";
  lines.push(base::cat(withData[0]->map, " ", withData[0]->mode, ": ", withData.length(), " matches with objective data",
                       withData.length() < records.length() ? base::cat(" (", records.length() - withData.length(), " without)") : ""));
  lines.push(lengthLine(withData));
  const auto mean = [&](base::Fn<double(base::Ref<MatchRecord>)> f) {
    return withData.reduce([&](double n, base::Ref<MatchRecord> r) { return n + f(r); }, 0.0) / withData.length();
  };
  const auto o = [&](base::Ref<MatchRecord> r) {
    return *r->objectives;
  };
  lines.push(base::cat(
      "per match, both teams together: camps ", base::toFixed(mean([&](base::Ref<MatchRecord> r) { return o(r)->camps[0] + o(r)->camps[1]; }), 1),
      ", buffs collected ", base::toFixed(mean([&](base::Ref<MatchRecord> r) { return o(r)->buffs[0] + o(r)->buffs[1]; }), 1), " (",
      base::toFixed(mean([&](base::Ref<MatchRecord> r) { return o(r)->steals[0] + o(r)->steals[1]; }), 1),
      " of them taken from the other team), Relay captures ",
      base::toFixed(mean([&](base::Ref<MatchRecord> r) { return o(r)->relayCaptures[0] + o(r)->relayCaptures[1]; }), 1), ", Relay held ",
      pct(mean([&](base::Ref<MatchRecord> r) { return (o(r)->relaySeconds[0] + o(r)->relaySeconds[1]) / base::max(1, r->minutes * 60); })),
      " of the match, Relay Credits ",
      base::toFixed(mean([&](base::Ref<MatchRecord> r) { return o(r)->relayCredits[0] + o(r)->relayCredits[1]; }), 0), ", Wreckers ",
      base::toFixed(mean([&](base::Ref<MatchRecord> r) { return o(r)->wreckers[0] + o(r)->wreckers[1]; }), 2)));
  lines.push("");
  lines.push("the team with more of it won (matches in which the teams differ)");
  const base::Array<std::tuple<std::string, base::Fn<double(base::Ref<MatchRecord>, double)>>> kinds = {
      {"Wreckers taken", [=](base::Ref<MatchRecord> r, double t) { return o(r)->wreckers[t]; }},
      {"Relay seconds held", [=](base::Ref<MatchRecord> r, double t) { return base::round(o(r)->relaySeconds[t]); }},
      {"Relay captures", [=](base::Ref<MatchRecord> r, double t) { return o(r)->relayCaptures[t]; }},
      {"buffs collected", [=](base::Ref<MatchRecord> r, double t) { return o(r)->buffs[t]; }},
      {"buffs taken from the enemy", [=](base::Ref<MatchRecord> r, double t) { return o(r)->steals[t]; }},
      {"camps cleared", [=](base::Ref<MatchRecord> r, double t) { return o(r)->camps[t]; }},
  };
  for (const auto& [name, value] : kinds) {
    const auto [wins, n, level] = moreWins(withData, value);
    lines.push(base::cat("  ", base::padEnd(name, 28), " ", rateLine(wins, n), level > 0 ? base::cat("   level in ", level) : ""));
  }
  lines.push("");
  lines.push(
      "takes by the lead the taking team had at that moment; reference = win rate of a team with a lead of that kind at the same minute, over all "
      "matches");
  const auto ref = reference(withData);
  for (const auto kind : base::Array<ObjectiveEventKind>{ObjectiveEventKind::wrecker, ObjectiveEventKind::relay, ObjectiveEventKind::steal}) {
    const base::Array<base::Array<double>> rows = {{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}};
    for (const auto& r : withData) {
      for (const auto& e : o(r)->events) {
        if (e->kind != kind) continue;
        const auto b = bucket(e->lead);
        rows[b].set(0, rows[b][0] + won(r, e->team));
        rows[b].set(1, rows[b][1] + 1);
        const auto minute = base::min(ref.length() - 1, base::max(0, base::round(e->tick / 1800) - 1));
        const auto cell = ref.get(minute) ? ref[minute].get(b) : base::Opt<base::Array<double>>{};
        if (cell && (*cell)[1] > 0) {
          rows[b].set(2, rows[b][2] + (*cell)[0] / (*cell)[1]);
          rows[b].set(3, rows[b][3] + 1);
        }
      }
    }
    const auto total = rows[0][1] + rows[1][1] + rows[2][1];
    lines.push(base::cat("  ", base::str(kind), ": ", total, " takes"));
    for (double b = 0; b < 3; b++) {
      const double wins = rows[b][0];
      const double n = rows[b][1];
      const double refSum = rows[b][2];
      const double refN = rows[b][3];
      if (n == 0) continue;
      const auto expected = refN > 0 ? refSum / refN : 0;
      lines.push(base::cat("    ", base::padEnd(BUCKETS()[b], 26), " ", pct(n / total), " of the takes; the taker won ", rateLine(wins, n),
                           ", reference ", pct(expected), ", difference ",
                           ((wins / n - expected) * 100 >= 0 ? "+" : "") + base::toFixed((wins / n - expected) * 100, 0), " points"));
    }
  }
  lines.push("");
  lines.push("coming back: the team that was behind in Credits earned at that minute won");
  for (const double minute : base::Array<double>{5, 10, 15, 20}) {
    for (const double gap : base::Array<double>{LEVEL_BAND, 2 * LEVEL_BAND}) {
      double wins = 0;
      double n = 0;
      for (const auto& r : withData) {
        const auto lead = o(r)->leadByMinute.get(minute - 1);
        if (!lead.has() || base::abs(*lead) <= gap) continue;
        n++;
        wins += won(r, *lead > 0 ? 1 : 0);
      }
      lines.push(base::cat("  minute ", base::padStart(base::str(minute), 2), ", behind by more than ", base::padStart(base::str(gap), 4), ": ",
                           rateLine(wins, n)));
    }
  }
  return lines.join("\n");
}

}  // namespace cl::league
