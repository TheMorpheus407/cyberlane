// Many matches' feel numbers (feel.ts) as one report: the 10th percentile, the median and the 90th of every
// quantity a player would notice, with the sample each stands on.
#include "league/feelReport.h"

#include "league/feel.h"

namespace cl::league {

static std::string fmt(double x);

base::Ref<Spread> spread(base::Array<double> values) {
  const auto v = values.filter([&](double x) { return base::isFinite(x); }).sort([&](double a, double b) { return a - b; });
  if (v.length() == 0) return base::make<Spread>({.n = 0, .p10 = 0, .median = 0, .p90 = 0, .mean = 0});
  const auto at = [&](double q) {
    const double i = (v.length() - 1) * q;
    const double lo = base::floor(i);
    return v[lo] + (v[base::min(v.length() - 1, lo + 1)] - v[lo]) * (i - lo);
  };
  return base::make<Spread>({.n = v.length(),
                             .p10 = at(0.1),
                             .median = at(0.5),
                             .p90 = at(0.9),
                             .mean = v.reduce([&](double a, double b) { return a + b; }, 0.0) / v.length()});
}

base::Ref<FeelReport> aggregate(base::Array<base::Ref<FeelRecord>> records) {
  const base::Record<base::Array<double>> sp;
  const base::Record<base::Ref<FeelReportShares>> sh;
  const base::Record<base::Record<base::Array<double>>> bots;
  const auto add = [&](std::string name, auto... values) {
    if (!sp.has(name)) sp.set(name, {});
    for (const double value : base::Array<double>{values...}) sp[name].push(value);
  };
  const auto share = [&](std::string name, double part, double of) {
    if (!sh.has(name)) sh.set(name, base::make<FeelReportShares>({.part = 0, .of = 0}));
    const auto s = sh[name];
    s->part += part;
    s->of += of;
  };
  const auto bot = [&](std::string type, std::string name, double value) {
    if (!bots.has(type)) bots.set(type, {});
    if (!bots[type].has(name)) bots[type].set(name, {});
    bots[type][name].push(value);
  };
  // The early lane: what an Operative loses to the wave, to the Operative opposite and to towers, and earns.
  const auto lane = [&](base::Ref<MatchFeel> m, base::Ref<SeatFeel> s) {
    const auto laneMinutes = base::min(LANE_SECONDS, m->seconds) / 60;
    const auto t = s->laneTaken;
    add("lane, minutes 0 to 10: Integrity lost to enemy Drones per minute", t->drone / laneMinutes);
    add("lane, minutes 0 to 10: Integrity lost to enemy Operatives per minute", t->operative / laneMinutes);
    add("lane, minutes 0 to 10: Integrity lost to enemy towers per minute", t->structure / laneMinutes);
    share("lane, minutes 0 to 10: Integrity lost that came from Drones", t->drone, t->drone + t->operative + t->structure);
    add("lane, minutes 0 to 10: deaths per seat", s->deaths.filter([&](base::Ref<Death> d) { return d->second < LANE_SECONDS; }).length());
    add("lane, minutes 0 to 10: Uplink casts per seat",
        s->trips.filter([&](base::Ref<Trip> x) { return x->via == TripVia::uplink && x->second < LANE_SECONDS; }).length());
    const auto early = s->slices.slice(0, LANE_SECONDS / SLICE_SECONDS);
    add("lane, minutes 0 to 10: Credits earned, start included", early.reduce([&](double n, base::Ref<Slice> x) { return n + x->earned; }, 0.0));
    add("lane, minutes 0 to 10: Credits from last hits", early.reduce([&](double n, base::Ref<Slice> x) { return n + x->lastHits; }, 0.0));
  };
  const auto death = [&](base::Ref<Death> d) {
    if (d->ttkSeconds != base::none) {
      add("time to kill, seconds", *d->ttkSeconds);
      add("basic attacks that hit in the killing engagement", d->attackHits);
      add("direct Program hits in the killing engagement", d->programHits);
    }
    share("deaths without damage from an enemy Operative", d->ttkSeconds == base::none ? 1 : 0, 1);
    share("deaths under an enemy tower", d->underTower ? 1 : 0, 1);
    share("deaths dealt by a Drone", d->source == "drone" ? 1 : 0, 1);
    share("deaths dealt by a tower", d->source == "structure" ? 1 : 0, 1);
    share("deaths during which an own structure fell", d->structuresLost > 0 ? 1 : 0, 1);
    add("respawn, seconds", d->respawnSeconds);
    const std::string bucket = d->second < 240   ? "minutes 0 to 4"
                               : d->second < 480 ? "minutes 4 to 8"
                               : d->second < 720 ? "minutes 8 to 12"
                                                 : "after minute 12";
    add(base::cat("respawn, seconds, death in ", bucket), d->respawnSeconds);
  };
  const auto trip = [&](base::Ref<Trip> t) {
    const std::string kind = t->via == TripVia::uplink ? "Uplink" : "walk home";
    if (t->via == TripVia::uplink) {
      share("Uplink channels completed", t->outcome == TripOutcome::completed ? 1 : 0, 1);
      share("Uplink channels broken", t->outcome == TripOutcome::broken ? 1 : 0, 1);
      if (t->outcome == TripOutcome::completed && t->backSeconds != base::none)
        add("Uplink: channel start to back within 12 m of the place left, seconds", *t->backSeconds);
    }
    if (t->outcome != TripOutcome::completed) return;
    if (t->awaySeconds != base::none) add(base::cat(kind, ": last action in the lane to first action back, seconds"), *t->awaySeconds);
    share(base::cat(kind, ": trips with a purchase"), t->shopped ? 1 : 0, 1);
    add(base::cat(kind, ": Integrity share when leaving"), t->integrityShare);
    add(base::cat(kind, ": Credits carried home"), t->credits);
  };
  const auto seat = [&](base::Ref<FeelRecord> r, base::Ref<MatchFeel> m, base::Ref<SeatFeel> s) {
    const std::string type = r->bots.get(s->seat).orElse("?");
    const auto minutes = m->seconds / 60;
    if (s->firstPurchaseSecond != base::none) {
      add("first purchase after the start, second", *s->firstPurchaseSecond);
      add("Credits held at the first purchase", s->firstPurchaseCredits);
      bot(type, "first purchase, s", *s->firstPurchaseSecond);
    }
    share("seats that never bought after the start", s->firstPurchaseSecond == base::none ? 1 : 0, 1);
    if (s->firstProgramSecond != base::none) add("first Program bought, second", *s->firstProgramSecond);
    add("purchases per seat and match", s->purchases);
    share("purchases made while dead", s->purchasesWhileDead, s->purchases);
    s->slices.forEach([&](base::Ref<Slice> slice, double i) {
      const auto length = base::min(SLICE_SECONDS, m->seconds - i * SLICE_SECONDS) / 60;
      if (length < 0.5) return;
      const auto label = base::cat("minutes ", (i * SLICE_SECONDS) / 60, " to ", ((i + 1) * SLICE_SECONDS) / 60);
      add(base::cat("Credits per minute, ", label), slice->earned / length);
      share(base::cat("from last hits, ", label), slice->lastHits, slice->earned);
      share(base::cat("from kills and assists, ", label), slice->takedowns, slice->earned);
      share(base::cat("passive, ", label), slice->passive, slice->earned);
    });
    PRICE_MINUTES().forEach([&](double minute, double i) {
      if (s->priceAt.get(i).has()) add(base::cat("build price at minute ", minute), s->priceAt[i]);
    });
    add("Credits unspent, share of all earned (mean over the match)", s->unspentShare);
    add("deaths per seat and match", s->deaths.length());
    bot(type, "deaths per match", s->deaths.length());
    for (const auto& d : s->deaths) death(d);
    add("dead, share of the match", s->deadSeconds / m->seconds);
    bot(type, "dead, share", s->deadSeconds / m->seconds);
    const auto uplinks = s->trips.filter([&](base::Ref<Trip> t) { return t->via == TripVia::uplink; });
    add("Uplink casts per seat and match", uplinks.length());
    add("Uplink casts per seat and 10 minutes", (uplinks.length() / minutes) * 10);
    bot(type, "Uplink casts per match", uplinks.length());
    add("walks home per seat and match", s->trips.length() - uplinks.length());
    for (const auto& t : s->trips) trip(t);
    const double away = s->trips.reduce([&](double n, base::Ref<Trip> t) { return n + t->awaySeconds.orElse(0); }, 0.0);
    add("away on trips home, share of the match", away / m->seconds);
    bot(type, "away on trips, share", away / m->seconds);
    add("in the own base while alive, share of the match", s->baseSeconds / m->seconds);
    add("nothing happens (10 s and longer), share of the time alive", s->aliveSeconds > 0 ? s->idleSeconds / s->aliveSeconds : 0);
    bot(type, "nothing happens, share", s->aliveSeconds > 0 ? s->idleSeconds / s->aliveSeconds : 0);
    // A trip home is itself a stretch without an action; what is left is waiting in the lane or walking to it.
    const double awayIdle =
        s->trips.reduce([&](double n, base::Ref<Trip> t) { return n + (t->awaySeconds.orElse(0) >= IDLE_SECONDS ? *t->awaySeconds : 0); }, 0.0);
    add("nothing happens outside trips home, share of the time alive",
        s->aliveSeconds > 0 ? base::max(0, s->idleSeconds - awayIdle) / s->aliveSeconds : 0);
    add("out of play (dead, on a trip home or idle), share of the match",
        base::min(1, (s->deadSeconds + base::max(away, s->idleSeconds)) / m->seconds));
    add("last hits per minute", s->lastHits / minutes);
    lane(m, s);
    share("last hits of the enemy Drones that died near the seat", s->lastHits, s->dronesDiedNear);
  };
  for (const auto& r : records) {
    const auto m = r->feel;
    const auto minutes = m->seconds / 60;
    add("match length, minutes", minutes);
    if (m->firstContactSecond != base::none) add("first damage between Operatives, second", *m->firstContactSecond);
    if (m->firstBloodSecond != base::none) add("first kill, second", *m->firstBloodSecond);
    share("matches without a kill", m->firstBloodSecond == base::none ? 1 : 0, 1);
    add("kills per match", m->kills);
    add("kills per 10 minutes", (m->kills / minutes) * 10);
    for (const auto& t : m->referenceTtk)
      add(base::cat("reference: seconds of basic attacks to kill the Operative opposite, minute ", t->minute), t->seconds);
    const base::Array<base::Array<double>> falls = {{}, {}};
    for (const auto& s : m->structures) falls[s->team].push(s->second);
    for (const auto& list : falls) {
      list.sort([&](double a, double b) { return a - b; }).forEach([&](double second, double i) {
        add(base::cat("structure ", i + 1, " of a team falls, minute"), second / 60);
      });
    }
    add("last change of the Credit lead, share of the match", m->lastLeadChangeSecond / m->seconds);
    share("matches in which the Credit lead never changed hands", m->lastLeadChangeSecond == 0 ? 1 : 0, 1);
    if (m->leaderAt4 >= 0 && r->winner.has() && (*r->winner == "A" || *r->winner == "B"))
      share("the side ahead in Credits at minute 4 wins", (*r->winner == "A" ? 0 : 1) == m->leaderAt4 ? 1 : 0, 1);
    for (const auto& s : m->seats) seat(r, m, s);
  }
  const base::Record<base::Ref<Spread>> spreads;
  for (const auto& name : sp.keys()) spreads.set(name, spread(sp[name]));
  const base::Record<base::Record<base::Ref<Spread>>> byBot;
  for (const auto& type : bots.keys().sort()) {
    byBot.set(type, {});
    for (const auto& name : bots[type].keys()) byBot[type].set(name, spread(bots[type][name]));
  }
  return base::make<FeelReport>({.matches = records.length(),
                                 .unfinished = records.filter([&](base::Ref<FeelRecord> r) { return !r->finished; }).length(),
                                 .spreads = spreads,
                                 .shares = sh,
                                 .byBot = byBot});
}

static std::string fmt(double x) {
  return base::abs(x) >= 100 ? base::toFixed(x, 0) : base::abs(x) >= 10 ? base::toFixed(x, 1) : base::toFixed(x, 2);
}

std::string formatFeel(base::Ref<FeelReport> report, std::string title) {
  const base::Array<std::string> lines = {title, base::cat(report->matches, " matches, ", report->unfinished, " not finished"), "",
                                          base::padEnd("quantity", 78) + base::padStart("n", 6) + base::padStart("p10", 9) +
                                              base::padStart("median", 9) + base::padStart("p90", 9) + base::padStart("mean", 9)};
  for (const auto& name : report->spreads.keys()) {
    const auto s = report->spreads[name];
    lines.push(base::padEnd(name, 78) + base::padStart(base::str(s->n), 6) + base::padStart(fmt(s->p10), 9) + base::padStart(fmt(s->median), 9) +
               base::padStart(fmt(s->p90), 9) + base::padStart(fmt(s->mean), 9));
  }
  lines.push("", base::padEnd("share", 78) + base::padStart("part", 9) + base::padStart("of", 9) + base::padStart("%", 7));
  for (const auto& name : report->shares.keys()) {
    const auto s = report->shares[name];
    lines.push(base::padEnd(name, 78) + base::padStart(fmt(s->part), 9) + base::padStart(fmt(s->of), 9) +
               base::padStart(s->of > 0 ? base::toFixed((100 * s->part) / s->of, 0) : "-", 7));
  }
  const auto columns = report->byBot.values().get(0).orElse(base::Record<base::Ref<Spread>>{}).keys();
  lines.push("", base::padEnd("medians per bot type", 24) + columns.map([&](std::string c) { return base::padStart(c, 24); }).join(""));
  for (const auto& type : report->byBot.keys()) {
    lines.push(base::padEnd(type, 24) + columns
                                            .map([&](std::string c) {
                                              const auto s = report->byBot[type].get(c);
                                              return base::padStart(fmt(s ? (*s)->median : 0), 24);
                                            })
                                            .join(""));
  }
  return lines.join("\n") + "\n";
}

}  // namespace cl::league
