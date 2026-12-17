// The league for script packages: lists of matches between the example bots of content/scripts (and their
// TypeScript models), one record per match, and the tables made from the records.
//
// A match list is plain data, so it can be split over several processes and the records put together again.
#include "league/scriptLeague.h"

#include "base/host.h"
#include "league/host.h"
#include "league/replay.h"
#include "league/search/stats.h"
#include "sim/math/hash.h"

namespace cl::league {

static base::Cell<base::Null<std::string>> codePrint();
static std::string name(std::string type);
static std::string pct(double x);
static std::string interval(base::Ref<Interval> ci);

base::Array<std::string> SCRIPT_BOTS() {
  static thread_local const base::Array<std::string> value = {"needle", "lockdown", "stinger", "bulwark", "lunge", "mire",
                                                              "ghost",  "baseline", "snare",   "ram",     "carry"};
  return value;
}

base::Record<std::string> MODEL_OF() {
  static thread_local const base::Record<std::string> value = {
      {"needle", "poke"},    {"lockdown", "burst"}, {"stinger", "onhit"}, {"bulwark", "tank"},
      {"lunge", "assassin"}, {"mire", "zone"},      {"ghost", "dodger"},  {"baseline", "augments"},
  };
  return value;
}

std::string scriptType(std::string name) {
  return "lua:bot-" + name;
}

base::Ref<MatchRecord> playPairing(base::Ref<MatchContent> content, base::Ref<Pairing> p, bool verify, double maxMinutes, BuildBook book) {
  const auto runScriptMatchResult = runScriptMatch(
      content, base::make<MatchOptions>(
                   {.seed = p->seed, .roster = teamOf(content, p->a, book), .rosterB = teamOf(content, p->b, book), .maxMinutes = maxMinutes}));
  const auto log = runScriptMatchResult->log;
  const auto summary = runScriptMatchResult->summary;
  const auto scripts = runScriptMatchResult->scripts;
  const auto sum = [&](std::string key) {
    const base::Array<double> out = {0, 0};
    for (const auto& pl : summary->players) {
      const double side = pl->team == "A" ? 0 : 1;
      out.set(side, out[side] + base::field<double>(pl, key));
    }
    return out;
  };
  const auto commands = sim::createHasher();
  for (const auto& window : log->windows) {
    commands->str(base::stringify(base::JsonArray{window["w"], window["c"].isNullish() ? base::Json(base::JsonArray{}) : window["c"]}));
  }
  return base::make<MatchRecord>({
      *p,
      content->mapId,
      content->modeId,
      summary->finished,
      summary->winner,
      summary->durationSeconds / 60,
      log->end["h"].asString(),
      commands->digest(),
      haltLines(scripts),
      verify ? base::Null<bool>(replayMatch(content, log)->ok) : base::none,
      summary->wallSeconds,
      scripts.reduce([&](double n, base::Ref<ScriptReport> s) { return n + s->packSeconds; }, 0.0),
      scripts.reduce([&](double n, base::Ref<ScriptReport> s) { return n + s->luaSeconds; }, 0.0),
      scripts.length(),
      summary->windows,
      scripts.reduce([&](double n, base::Ref<ScriptReport> s) { return base::max(n, s->instructionsPeak); }, 0.0),
      scripts.length() > 0 ? scripts.reduce([&](double n, base::Ref<ScriptReport> s) { return n + s->instructionsMean; }, 0.0) / scripts.length() : 0,
      scripts.reduce([&](double n, base::Ref<ScriptReport> s) { return base::max(n, s->memoryPeakBytes); }, 0.0),
      sum("kills"),
      sum("lastHits"),
      sum("denies"),
      sum("casts"),
      summary->objectives,
      base::Array<double>{summary->players.filter([&](base::Ref<PlayerSummary> pl) { return pl->team == "A"; })
                              .reduce([&](double n, base::Ref<PlayerSummary> pl) { return n + pl->creditsEarned; }, 0.0),
                          summary->players.filter([&](base::Ref<PlayerSummary> pl) { return pl->team == "B"; })
                              .reduce([&](double n, base::Ref<PlayerSummary> pl) { return n + pl->creditsEarned; }, 0.0)},
  });
}

// ---- match lists ------------------------------------------------------------------------------------------------

/** Every bot against its neighbour in the list (the last against the first), so that each plays in every seed. */
base::Array<base::Ref<Pairing>> finishList(base::Array<double> seeds, base::Array<std::string> bots) {
  const base::Array<base::Ref<Pairing>> out = {};
  for (const auto& seed : seeds) {
    for (double i = 0; i < bots.length(); i += 2) {
      // The pairing shifts with the seed, so that over ten seeds every bot meets several others on both sides.
      const auto a = bots[base::mod(i + seed, bots.length())];
      const auto b = bots[base::mod(i + 1 + seed, bots.length())];
      out.push(base::mod(seed, 2) == 0 ? base::make<Pairing>({.a = scriptType(a), .b = scriptType(b), .seed = seed})
                                       : base::make<Pairing>({.a = scriptType(b), .b = scriptType(a), .seed = seed}));
    }
  }
  return out;
}

/** Every ported bot against its TypeScript model, each seed with the sides swapped. */
base::Array<base::Ref<Pairing>> versusList(base::Array<double> seeds) {
  const base::Array<base::Ref<Pairing>> out = {};
  for (const auto& name : MODEL_OF().keys()) {
    // The build bots of @cyberlane/botclient put a laner on every seat, so the script does the same here
    // (the variant "lanes"): the comparison is about the port, not about what a jungler is worth.
    const auto script = scriptType(name) + ":lanes";
    for (const auto& seed : seeds) {
      out.push(base::make<Pairing>({.a = script, .b = MODEL_OF()[name], .seed = seed}));
      out.push(base::make<Pairing>({.a = MODEL_OF()[name], .b = script, .seed = seed}));
    }
  }
  return out;
}

/** Every bot against every other, each seed with the sides swapped. */
base::Array<base::Ref<Pairing>> tableList(base::Array<double> seeds, base::Array<std::string> bots) {
  const base::Array<base::Ref<Pairing>> out = {};
  for (double i = 0; i < bots.length(); i++) {
    for (double j = i + 1; j < bots.length(); j++) {
      for (const auto& seed : seeds) {
        out.push(base::make<Pairing>({.a = scriptType(bots[i]), .b = scriptType(bots[j]), .seed = seed}));
        out.push(base::make<Pairing>({.a = scriptType(bots[j]), .b = scriptType(bots[i]), .seed = seed}));
      }
    }
  }
  return out;
}

/** The same team on both sides: eight Lua bots, or their TypeScript models, for the speed comparison. */
base::Array<base::Ref<Pairing>> speedList(base::Array<double> seeds, base::Array<std::string> bots) {
  const base::Array<base::Ref<Pairing>> out = {};
  for (const auto& seed : seeds)
    for (const auto& bot : bots) out.push(base::make<Pairing>({.a = bot, .b = bot, .seed = seed}));
  return out;
}

/** Two bot types against each other, each seed with the sides swapped. */
base::Array<base::Ref<Pairing>> duelList(std::string a, std::string b, base::Array<double> seeds) {
  const base::Array<base::Ref<Pairing>> out = {};
  for (const auto& seed : seeds) {
    out.push(base::make<Pairing>({.a = a, .b = b, .seed = seed}));
    out.push(base::make<Pairing>({.a = b, .b = a, .seed = seed}));
  }
  return out;
}

/**
 * The confirmation list: every candidate against every bot of the reference group, each seed with the sides
 * swapped. A candidate is a bot type; the league's search hands over its builds as `gen:<name>`.
 */
base::Array<base::Ref<Pairing>> confirmList(base::Array<std::string> candidates, base::Array<double> seeds, base::Array<std::string> refs) {
  const base::Array<base::Ref<Pairing>> out = {};
  for (const auto& c : candidates) {
    for (const auto& ref : refs) {
      for (const auto& seed : seeds) {
        out.push(base::make<Pairing>({.a = c, .b = scriptType(ref), .seed = seed}));
        out.push(base::make<Pairing>({.a = scriptType(ref), .b = c, .seed = seed}));
      }
    }
  }
  return out;
}

/** The probe list: every probe against its twin, each seed with the sides swapped (probes.ts). */
base::Array<base::Ref<Pairing>> probeList(base::Array<std::string> probes, base::Array<double> seeds, base::Fn<std::string(std::string name)> twin) {
  const base::Array<base::Ref<Pairing>> out = {};
  for (const auto& p : probes) {
    for (const auto& pairing : duelList(GENERIC_PREFIX + p, GENERIC_PREFIX + twin(p), seeds)) out.push(pairing);
  }
  return out;
}

/**
 * The probes: one row per probe with what it bought instead of Augments, its rate against its twin, the 95 %
 * interval and the verdict against one half.
 */
std::string formatProbes(base::Array<base::Ref<MatchRecord>> records, base::Array<std::string> probes, base::Fn<double(std::string name)> price) {
  if (records.length() == 0) return "no matches";
  const base::Array<std::string> lines = {};
  lines.push(base::cat(records[0]->map, " ", records[0]->mode, ": ", probes.length(),
                       " probes, each against its twin (the same Augment order without the probe's purchase), sides swapped, ", records.length(),
                       " matches"));
  lines.push(base::Array<std::string>{base::padEnd("probe", 24), base::padStart("price", 6), base::padStart("wins", 9), base::padStart("rate", 6),
                                      base::padStart("95 % interval", 14), base::padStart("verdict", 10), base::padStart("minutes", 8)}
                 .join(" "));
  for (const auto& p : probes) {
    const auto type = GENERIC_PREFIX + p;
    const auto mine = records.filter([&](base::Ref<MatchRecord> r) { return r->a == type || r->b == type; });
    if (mine.length() == 0) continue;
    const auto s = standing(mine, type);
    const std::string verdict = s->low > 0.5 ? "too cheap" : s->high < 0.5 ? "too dear" : "open";
    lines.push(base::Array<std::string>{base::padEnd(p, 24), base::padStart(base::str(price(p)), 6),
                                        base::padStart(base::cat(s->wins, "/", s->games), 9), base::padStart(pct(s->rate), 6),
                                        base::padStart(interval(base::make<Interval>({.low = s->low, .high = s->high})), 14),
                                        base::padStart(verdict, 10), base::padStart(base::toFixed(s->minutes, 1), 8)}
                   .join(" "));
  }
  lines.push("");
  lines.push(
      "price: what the probe's opening costs more than its twin's, in Credits (a Program that scales with the build costs more later). verdict: too "
      "cheap = the whole 95 % interval lies above one half (the purchase returns more than the Augments its twin bought instead), too dear = wholly "
      "below, open = the interval contains one half");
  lines.push(lengthLine(records));
  const auto bad = problems(records);
  lines.push(bad.length() == 0 ? "every match ended, no script was halted" : base::cat(bad.length(), " PROBLEMS:"));
  for (const auto& b : bad) lines.push("  " + b);
  return lines.join("\n");
}

// ---- journal ----------------------------------------------------------------------------------------------------

static base::Cell<base::Null<std::string>> codePrint() {
  static thread_local const base::Cell<base::Null<std::string>> value(base::none);
  return value;
}

/**
 * Fingerprint of everything besides the content files that decides how a match of scripts goes: the rules core,
 * the TypeScript bots, the script host with its helper library, the script packages, and the match loop.
 * A journal keyed with it never answers a match from before a change to any of them.
 */
std::string codeFingerprint() {
  if (codePrint().get().has()) return *codePrint().get();
  const auto packagesDir = base::repoPath("native");
  const base::Array<std::string> files = {};
  base::Fn<void(std::string)> collect;
  collect = [&](std::string dir) {
    for (const auto& entry : base::readDir(dir).sort()) {
      const auto path = joinPath(dir, entry);
      if (base::isDirectory(path))
        collect(path);
      else if (base::RegExp(R"(\.(h|cpp|lua|json)$)").test(entry))
        files.push(path);
    }
  };
  for (const auto& dir : base::Array<std::string>{joinPath(packagesDir, "sim"), joinPath(packagesDir, "bots"), joinPath(packagesDir, "script"),
                                                  joinPath(CONTENT_DIR(), "scripts")})
    collect(dir);
  for (const auto& file : base::Array<std::string>{"match.cpp", "scripts.cpp", "log.cpp", "replay.cpp"})
    files.push(joinPath(packagesDir, "league", file));
  const auto h = sim::createHasher();
  for (const auto& file : files) {
    h->str(base::slice(file, base::length(packagesDir)));
    h->str(base::readTextFile(file));
  }
  codePrint().set(h->digest());
  return *codePrint().get();
}

/** Key of one match in a journal: the pairing, the builds it names, the content, the code, and how it is played. */
std::string pairingKey(base::Ref<MatchContent> content, base::Ref<Pairing> p, bool verify, double maxMinutes, BuildBook book) {
  const auto h = sim::createHasher();
  h->str(base::stringify(base::JsonArray{p->a, p->b, p->seed, content->mapId, content->modeId, verify, maxMinutes}));
  h->str(base::stringify(base::Array<base::Null<base::Ref<bots::BuildSpec>>>{buildOf(p->a, book), buildOf(p->b, book)}));
  h->str(content->fingerprint->map + content->fingerprint->balance + content->fingerprint->mode + content->fingerprint->pricing);
  h->str(codeFingerprint());
  const auto g = sim::createHasher();
  g->str("script-league");
  g->str(base::stringify(p));
  return h->digest() + g->digest();
}

/** One line for a duel: how often the first type won, and what both sides did on average. */
std::string formatDuel(base::Array<base::Ref<MatchRecord>> records, std::string a, std::string b) {
  if (records.length() == 0) return "no matches";
  double winsA = 0;
  double winsB = 0;
  const base::Record<base::Array<double>> stat = {{"lastHits", {0, 0}}, {"denies", {0, 0}}, {"kills", {0, 0}}, {"casts", {0, 0}}};
  for (const auto& r : records) {
    const double side = r->a == a ? 0 : 1;
    if (r->winner == (side == 0 ? "A" : "B"))
      winsA++;
    else if (r->winner == (side == 0 ? "B" : "A"))
      winsB++;
    for (const auto& key : base::Array<std::string>{"lastHits", "denies", "kills", "casts"}) {
      stat[key].set(0, stat[key][0] + base::field<base::Array<double>>(r, key)[side]);
      stat[key].set(1, stat[key][1] + base::field<base::Array<double>>(r, key)[1 - side]);
    }
  }
  const auto n = records.length();
  const auto per = [&](base::Array<double> v) {
    return base::cat(base::toFixed(v[0] / n, 1), ":", base::toFixed(v[1] / n, 1));
  };
  const auto minutes = records.reduce([&](double x, base::Ref<MatchRecord> r) { return x + r->minutes; }, 0.0) / n;
  const auto ci = wilson(winsA + (n - winsA - winsB) / 2, n);
  const base::Array<std::string> lines = {
      base::cat(records[0]->map, " ", records[0]->mode, ": ", a, " against ", b, ", ", n, " matches, sides swapped, ", base::toFixed(minutes, 1),
                " minutes on average"),
      base::cat("  ", a, " wins ", winsA, " (", base::toFixed((winsA / n) * 100, 0), " %, 95 % interval ", interval(ci), "), ", b, " wins ", winsB,
                ", other ", n - winsA - winsB, "; per match last hits ", per(stat["lastHits"]), ", denies ", per(stat["denies"]), ", kills ",
                per(stat["kills"]), ", casts ", per(stat["casts"])),
  };
  for (const auto& p : problems(records)) lines.push("  PROBLEM: " + p);
  return lines.join("\n");
}

// ---- tables -----------------------------------------------------------------------------------------------------

/** "lua:bot-needle:lanes" to "needle"; a build name stays as it is. */
static std::string name(std::string type) {
  if (base::startsWith(type, GENERIC_PREFIX) || base::startsWith(type, TS_PREFIX)) return type;
  return base::startsWith(type, SCRIPT_PREFIX + "bot-") ? base::split(base::slice(type, base::length("lua:bot-")), ":")[0] : type;
}

static std::string pct(double x) {
  return base::padStart(base::toFixed(x * 100, 0), 3) + " %";
}

/** "41 to 58 %". */
static std::string interval(base::Ref<Interval> ci) {
  return base::cat(base::toFixed(ci->low * 100, 0), " to ", base::toFixed(ci->high * 100, 0), " %");
}

/**
 * Wins of a bot type over a list of records, draws and unfinished matches as halves, with the 95 % Wilson
 * interval of the rate.
 */
base::Ref<StandingResult> standing(base::Array<base::Ref<MatchRecord>> records, std::string type) {
  double games = 0;
  double wins = 0;
  double minutes = 0;
  for (const auto& r : records) {
    const double side = r->a == type ? 0 : r->b == type ? 1 : -1;
    if (side < 0) continue;
    games++;
    minutes += r->minutes;
    if (r->winner == (side == 0 ? "A" : "B"))
      wins += 1;
    else if (r->winner != (side == 0 ? "B" : "A"))
      wins += 0.5;
  }
  const auto ci = wilson(wins, games);
  return base::make<StandingResult>({.games = games,
                                     .wins = wins,
                                     .rate = games > 0 ? wins / games : 0,
                                     .low = ci->low,
                                     .high = ci->high,
                                     .minutes = games > 0 ? minutes / games : 0});
}

/** Share of the matches whose length lies in the target range of the map (spec v3 section 3), and the mean length. */
std::string lengthLine(base::Array<base::Ref<MatchRecord>> records) {
  if (records.length() == 0) return "";
  const auto district = records[0]->map == "district";
  const double lo = district ? 20 : 10;
  const double hi = district ? 30 : 15;
  const auto inside = records.filter([&](base::Ref<MatchRecord> r) { return r->minutes >= lo && r->minutes <= hi; }).length();
  const auto mean = records.reduce([&](double n, base::Ref<MatchRecord> r) { return n + r->minutes; }, 0.0) / records.length();
  const auto sorted = records.map([&](base::Ref<MatchRecord> r) { return r->minutes; }).sort([&](double x, double y) { return x - y; });
  return base::cat("match length: mean ", base::toFixed(mean, 1), " minutes, median ", base::toFixed(sorted[base::floor(sorted.length() / 2)], 1),
                   ", ", base::toFixed((inside / records.length()) * 100, 0), " % inside the target of ", lo, " to ", hi, " minutes, ",
                   base::toFixed((sorted.filter([&](double m) { return m < lo; }).length() / records.length()) * 100, 0), " % shorter, ",
                   base::toFixed((sorted.filter([&](double m) { return m > hi; }).length() / records.length()) * 100, 0), " % longer");
}

/**
 * The confirmation of candidates: one row per candidate with its rate against the reference group, the 95 %
 * interval and the verdict against the 65 % mark, then its rate against each reference bot.
 */
std::string formatConfirm(base::Array<base::Ref<MatchRecord>> records, base::Array<std::string> candidates, base::Array<std::string> refs) {
  if (records.length() == 0) return "no matches";
  const base::Array<std::string> lines = {};
  const auto present =
      refs.filter([&](std::string b) { return records.some([&](base::Ref<MatchRecord> r) { return name(r->a) == b || name(r->b) == b; }); });
  lines.push(base::cat(records[0]->map, " ", records[0]->mode, ": ", candidates.length(), " candidates against ", present.length(),
                       " reference scripts, sides swapped, ", records.length(), " matches"));
  lines.push(base::Array<std::string>{base::padEnd("candidate", 22), base::padStart("wins", 9), base::padStart("rate", 6),
                                      base::padStart("95 % interval", 14), base::padStart("verdict", 9), base::padStart("minutes", 8),
                                      "  against " + present.map([&](std::string b) { return base::padStart(base::slice(b, 0, 6), 6); }).join(" ")}
                 .join(" "));
  double sum = 0;
  double above = 0;
  double clearly = 0;
  for (const auto& c : candidates) {
    const auto mine = records.filter([&](base::Ref<MatchRecord> r) { return r->a == c || r->b == c; });
    if (mine.length() == 0) continue;
    const auto s = standing(mine, c);
    sum += s->rate;
    if (s->rate > 0.65) above++;
    if (s->low > 0.65) clearly++;
    const std::string verdict = s->low > 0.65 ? "above" : s->high < 0.65 ? "below" : "open";
    const auto cells = present.map([&](std::string b) {
      const auto games = mine.filter([&](base::Ref<MatchRecord> r) { return name(r->a) == b || name(r->b) == b; });
      return games.length() == 0 ? base::padStart("", 6) : base::padStart(base::toFixed(standing(games, c)->rate * 100, 0), 6);
    });
    lines.push(base::Array<std::string>{base::padEnd(c, 22), base::padStart(base::cat(s->wins, "/", s->games), 9), base::padStart(pct(s->rate), 6),
                                        base::padStart(interval(base::make<Interval>({.low = s->low, .high = s->high})), 14),
                                        base::padStart(verdict, 9), base::padStart(base::toFixed(s->minutes, 1), 8), "          " + cells.join(" ")}
                   .join(" "));
  }
  const auto n =
      candidates.filter([&](std::string c) { return records.some([&](base::Ref<MatchRecord> r) { return r->a == c || r->b == c; }); }).length();
  lines.push("");
  lines.push(base::cat("mean win rate ", base::toFixed((sum / base::max(1, n)) * 100, 0), " %; ", above, " of ", n, " candidates above 65 %, ",
                       clearly, " of them with the whole 95 % interval above 65 %"));
  lines.push("verdict: above = the whole 95 % interval lies above 65 %, below = wholly under it, open = the interval contains 65 %");
  lines.push(lengthLine(records));
  const auto bad = problems(records);
  lines.push(bad.length() == 0 ? "every match ended, no script was halted" : base::cat(bad.length(), " PROBLEMS:"));
  for (const auto& b : bad) lines.push("  " + b);
  return lines.join("\n");
}

base::Array<std::string> problems(base::Array<base::Ref<MatchRecord>> records) {
  const base::Array<std::string> out = {};
  for (const auto& r : records) {
    const auto label = base::cat(r->map, " ", r->mode, " seed ", r->seed, " ", name(r->a), " against ", name(r->b));
    if (!r->finished) out.push(base::cat(label, ": not finished after ", base::toFixed(r->minutes, 1), " minutes"));
    for (const auto& h : r->halts) out.push(base::cat(label, ": ", h));
    if (r->replayIdentical == false) out.push(base::cat(label, ": the replay from the command log diverged"));
  }
  return out;
}

/** The completion check: one line per match, then what went wrong, if anything. */
std::string formatFinish(base::Array<base::Ref<MatchRecord>> records) {
  const base::Array<std::string> lines = {};
  if (records.length() == 0) return "no matches";
  lines.push(base::cat(records[0]->map, " ", records[0]->mode, ": ", records.length(), " matches"));
  lines.push("seed  team A     team B      time  winner  replay     instructions per window (mean, peak)");
  for (const auto& r : records.slice().sort(
           [&](base::Ref<MatchRecord> x, base::Ref<MatchRecord> y) { return base::truthyOr(x->seed - y->seed, base::localeCompare(x->a, y->a)); })) {
    lines.push(base::Array<std::string>{
        base::padStart(base::str(r->seed), 4),
        " " + base::padEnd(name(r->a), 10),
        base::padEnd(name(r->b), 10),
        base::padStart(base::toFixed(r->minutes, 1), 5),
        base::padStart(r->finished ? r->winner.orElse("-") : "ABORTED", 7),
        " " + base::padEnd(r->replayIdentical == base::none ? "-"
                           : *r->replayIdentical            ? "identical"
                                                            : "DIVERGED",
                           10),
        base::padStart(base::str(base::round(r->instructionsMean)), 7),
        base::padStart(base::str(r->instructionsPeak), 8),
        r->halts.length() > 0 ? " HALTED" : "",
    }
                   .join(" "));
  }
  const base::Record<double> appearances = {};
  for (const auto& r : records)
    for (const auto& t : base::Array<std::string>{r->a, r->b}) appearances.set(name(t), appearances.get(name(t)).orElse(0) + 1);
  lines.push("matches per bot: " + appearances.keys().sort().map([&](std::string k) { return base::cat(k, " ", appearances[k]); }).join(", "));
  const auto bad = problems(records);
  const auto minutes = records.map([&](base::Ref<MatchRecord> r) { return r->minutes; });
  lines.push(base::cat("match length ", base::toFixed(base::min(minutes), 1), " to ", base::toFixed(base::max(minutes), 1),
                       " minutes; peak of VM instructions in one window ",
                       base::max(records.map([&](base::Ref<MatchRecord> r) { return r->instructionsPeak; })), "; peak memory ",
                       base::toFixed(base::max(records.map([&](base::Ref<MatchRecord> r) { return r->memoryPeakBytes; })) / 1048576, 1), " MB"));
  lines.push(bad.length() == 0 ? "every match ended with a destroyed Core, no script was halted, every replay was identical"
                               : base::cat(bad.length(), " PROBLEMS:"));
  for (const auto& b : bad) lines.push("  " + b);
  return lines.join("\n");
}

/** Lua bot against its TypeScript model. */
std::string formatVersus(base::Array<base::Ref<MatchRecord>> records) {
  const base::Array<std::string> lines = {};
  if (records.length() == 0) return "no matches";
  lines.push(base::cat(records[0]->map, " ", records[0]->mode, ": each script against the TypeScript bot it was ported from, sides swapped"));
  lines.push("script     model     matches  script wins  model wins  other   rate   last hits S:M  denies S:M  kills S:M   casts S:M");
  for (const auto& bot : MODEL_OF().keys()) {
    const auto mine =
        records.filter([&](base::Ref<MatchRecord> r) { return name(r->a) == bot || name(r->b) == bot; }).filter([&](base::Ref<MatchRecord> r) {
          return isScript(r->a) != isScript(r->b);
        });
    if (mine.length() == 0) continue;
    double wins = 0;
    double losses = 0;
    const base::Record<base::Array<double>> stat = {{"lastHits", {0, 0}}, {"denies", {0, 0}}, {"kills", {0, 0}}, {"casts", {0, 0}}};
    for (const auto& r : mine) {
      const double side = isScript(r->a) ? 0 : 1;
      const auto won = r->winner == (side == 0 ? "A" : "B");
      const auto lost = r->winner == (side == 0 ? "B" : "A");
      if (won) wins++;
      if (lost) losses++;
      for (const auto& key : base::Array<std::string>{"lastHits", "denies", "kills", "casts"}) {
        stat[key].set(0, stat[key][0] + base::field<base::Array<double>>(r, key)[side]);
        stat[key].set(1, stat[key][1] + base::field<base::Array<double>>(r, key)[1 - side]);
      }
    }
    const auto per = [&](base::Array<double> v) {
      return base::cat(base::toFixed(v[0] / mine.length(), 0), ":", base::toFixed(v[1] / mine.length(), 0));
    };
    lines.push(base::Array<std::string>{
        base::padEnd(bot, 10),
        base::padEnd(MODEL_OF()[bot], 9),
        base::padStart(base::str(mine.length()), 7),
        base::padStart(base::str(wins), 12),
        base::padStart(base::str(losses), 11),
        base::padStart(base::str(mine.length() - wins - losses), 6),
        base::padStart(pct(wins / mine.length()), 7),
        base::padStart(per(stat["lastHits"]), 14),
        base::padStart(per(stat["denies"]), 11),
        base::padStart(per(stat["kills"]), 10),
        base::padStart(per(stat["casts"]), 11),
    }
                   .join(" "));
  }
  const auto bad = problems(records);
  for (const auto& b : bad) lines.push("PROBLEM: " + b);
  return lines.join("\n");
}

/** Every bot against every other: one row per bot, then the matrix. */
std::string formatTable(base::Array<base::Ref<MatchRecord>> records, base::Array<std::string> bots) {
  const base::Array<std::string> lines = {};
  if (records.length() == 0) return "no matches";
  const auto present =
      bots.filter([&](std::string b) { return records.some([&](base::Ref<MatchRecord> r) { return name(r->a) == b || name(r->b) == b; }); });
  const auto minutes = records.map([&](base::Ref<MatchRecord> r) { return r->minutes; });
  lines.push(base::cat(records[0]->map, " ", records[0]->mode, ": ", present.length(), " scripts, ", records.length(), " matches, ",
                       base::toFixed(base::min(minutes), 1), " to ", base::toFixed(base::max(minutes), 1), " minutes"));
  lines.push("script       wins   matches   rate  95 % interval   kills  deaths  last hits  denies  casts   minutes");
  for (const auto& bot : present) {
    const auto mine = records.filter([&](base::Ref<MatchRecord> r) { return name(r->a) == bot || name(r->b) == bot; });
    double wins = 0;
    double kills = 0;
    double deaths = 0;
    double lastHits = 0;
    double denies = 0;
    double casts = 0;
    double mins = 0;
    for (const auto& r : mine) {
      const double side = name(r->a) == bot ? 0 : 1;
      if (r->winner == (side == 0 ? "A" : "B")) wins++;
      kills += r->kills[side];
      deaths += r->kills[1 - side];
      lastHits += r->lastHits[side];
      denies += r->denies[side];
      casts += r->casts[side];
      mins += r->minutes;
    }
    const auto n = mine.length();
    lines.push(base::Array<std::string>{
        base::padEnd(bot, 10),
        base::padStart(base::str(wins), 6),
        base::padStart(base::str(n), 9),
        base::padStart(pct(wins / n), 6),
        base::padStart(interval(wilson(wins, n)), 14),
        base::padStart(base::toFixed(kills / n, 1), 7),
        base::padStart(base::toFixed(deaths / n, 1), 7),
        base::padStart(base::toFixed(lastHits / n, 0), 10),
        base::padStart(base::toFixed(denies / n, 0), 7),
        base::padStart(base::toFixed(casts / n, 0), 6),
        base::padStart(base::toFixed(mins / n, 1), 9),
    }
                   .join(" "));
  }
  lines.push("");
  lines.push("wins of the row's script against the column's script, in percent of their matches:");
  lines.push(base::Array<std::string>{base::padEnd("", 10)}
                 .concat(present.map([&](std::string b) { return base::padStart(base::slice(b, 0, 8), 8); }))
                 .join(" "));
  for (const auto& row : present) {
    const auto cells = base::Array<std::string>{base::padEnd(row, 10)};
    for (const auto& col : present) {
      if (row == col) {
        cells.push(base::padStart("-", 8));
        continue;
      }
      const auto games = records.filter(
          [&](base::Ref<MatchRecord> r) { return (name(r->a) == row && name(r->b) == col) || (name(r->a) == col && name(r->b) == row); });
      if (games.length() == 0) {
        cells.push(base::padStart("", 8));
        continue;
      }
      const auto wins = games.filter([&](base::Ref<MatchRecord> r) { return r->winner == (name(r->a) == row ? "A" : "B"); }).length();
      cells.push(base::padStart(base::toFixed((wins / games.length()) * 100, 0), 8));
    }
    lines.push(cells.join(" "));
  }
  const auto bad = problems(records);
  lines.push("");
  lines.push(lengthLine(records));
  lines.push(bad.length() == 0 ? "every match ended, no script was halted" : base::cat(bad.length(), " PROBLEMS:"));
  for (const auto& b : bad) lines.push("  " + b);
  return lines.join("\n");
}

/** Game minutes per second of computing, and where the time goes. */
std::string formatSpeed(base::Array<base::Ref<MatchRecord>> records) {
  const base::Array<std::string> lines = {};
  if (records.length() == 0) return "no matches";
  lines.push(base::cat(records[0]->map, " ", records[0]->mode, ": speed with the same bot on every seat"));
  lines.push(
      "bots                matches  game min  seconds  game min/s   of which: packing views   in Lua   rules core and the rest   instr/window (mean, "
      "peak)");
  const base::Map<std::string, base::Array<base::Ref<MatchRecord>>> groups = {};
  for (const auto& r : records) {
    const std::string key = r->scripts > 0 ? "lua" : "typescript";
    groups.set(key, groups.get(key).orElse({}).concat(base::Array<base::Ref<MatchRecord>>{r}));
  }
  for (const auto& [key, list] : groups) {
    const auto game = list.reduce([&](double n, base::Ref<MatchRecord> r) { return n + r->minutes; }, 0.0);
    const auto wall = list.reduce([&](double n, base::Ref<MatchRecord> r) { return n + r->wallSeconds; }, 0.0);
    const auto pack = list.reduce([&](double n, base::Ref<MatchRecord> r) { return n + r->packSeconds; }, 0.0);
    const auto lua = list.reduce([&](double n, base::Ref<MatchRecord> r) { return n + r->luaSeconds; }, 0.0);
    const auto rest = wall - pack - lua;
    lines.push(base::Array<std::string>{
        base::padEnd(key == "lua" ? "Lua scripts" : "TypeScript bots", 19),
        base::padStart(base::str(list.length()), 7),
        base::padStart(base::toFixed(game, 0), 9),
        base::padStart(base::toFixed(wall, 1), 8),
        base::padStart(base::toFixed(game / wall, 2), 11),
        base::padStart(base::cat(base::toFixed(pack, 1), " s (", base::trim(pct(pack / wall)), ")"), 26),
        base::padStart(base::cat(base::toFixed(lua, 1), " s (", base::trim(pct(lua / wall)), ")"), 16),
        base::padStart(base::cat(base::toFixed(rest, 1), " s (", base::trim(pct(rest / wall)), ")"), 22),
        key == "lua"
            ? base::cat("   ",
                        base::round(list.reduce([&](double n, base::Ref<MatchRecord> r) { return n + r->instructionsMean; }, 0.0) / list.length()),
                        ", ", base::max(list.map([&](base::Ref<MatchRecord> r) { return r->instructionsPeak; })))
            : "",
    }
                   .join(" "));
  }
  return lines.join("\n");
}

}  // namespace cl::league
