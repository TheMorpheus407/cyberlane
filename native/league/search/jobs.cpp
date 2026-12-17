// One match as a job: plain data in, plain data out, so that it can run in this process or in a worker thread
// and be remembered in a journal. A job names both teams (a registered build, or a build given in full), the
// map, the mode, the seed, and optionally coefficients that differ from content/pricing.json (calibration runs).
#include "league/search/jobs.h"

#include "league/content.h"
#include "league/match.h"
#include "sim/content/data.h"
#include "sim/math/hash.h"

namespace cl::league {

static base::Ref<MatchContent> contentFor(base::Ref<MatchJob> job);
static base::Array<base::Ref<BotSpec>> roster(base::Ref<MatchContent> content, base::Ref<TeamSpec> team);

static base::Map<std::string, base::Ref<MatchContent>> contents() {
  static thread_local const base::Map<std::string, base::Ref<MatchContent>> value{};
  return value;
}

static base::Ref<MatchContent> contentFor(base::Ref<MatchJob> job) {
  const auto id = base::cat(job->map, "/", job->mode);
  auto base_ = contents().get(id);
  if (!base_) {
    base_ = loadContent(job->map, job->mode);
    contents().set(id, *base_);
  }
  if (!job->coefficients) return *base_;
  const auto pricing = base::make<sim::PricingData>({.version = base_->pricing->version, .coefficients = base_->pricing->coefficients.clone()});
  for (const auto& name : job->coefficients->keys()) {
    const auto old = pricing->coefficients.get(name);
    pricing->coefficients.set(name, base::make<sim::PricingCoefficient>(
                                        {.value = (*job->coefficients)[name], .why = old ? old->why : "set by a calibration run of the league"}));
  }
  const auto copy = base::make<MatchContent>(**base_);
  copy->pricing = pricing;
  return copy;
}

/** Fingerprint of everything a job's result depends on besides the code: the job and the content files. */
std::string jobKey(base::Ref<MatchJob> job) {
  const auto copy = base::make<MatchJob>(*job);
  copy->coefficients = base::none;
  const auto c = contentFor(copy);
  const auto h = sim::createHasher();
  h->str(base::stringify(job));
  h->str(c->fingerprint->map + c->fingerprint->balance + c->fingerprint->mode + c->fingerprint->pricing);
  const auto g = sim::createHasher();
  g->str("league-job");
  g->str(base::stringify(base::Array<base::Json>{job->seed, job->a->name, job->b->name, job->map, job->mode}));
  g->str(base::stringify(job));
  return h->digest() + g->digest();
}

static base::Array<base::Ref<BotSpec>> roster(base::Ref<MatchContent> content, base::Ref<TeamSpec> team) {
  return content->mode->defaultBots.orElse({}).map([&](base::Ref<sim::ModeDataDefaultBots> d) {
    return team->build ? base::make<BotSpec>({.type = team->name, .lane = d->lane, .build = team->build})
                       : base::make<BotSpec>({.type = team->name, .lane = d->lane});
  });
}

/** Runs one job in this thread. */
base::Ref<MatchOutcome> runJob(base::Ref<MatchJob> job) {
  const auto content = contentFor(job);
  const auto runMatchResult = runMatch(content, base::make<MatchOptions>({
                                                    .seed = job->seed,
                                                    .roster = roster(content, job->a),
                                                    .rosterB = roster(content, job->b),
                                                    .maxMinutes = job->maxMinutes,
                                                    .sampleMinutes = job->sampleMinutes,
                                                    .telemetry = job->telemetry == true,
                                                    .keepLog = false,
                                                }));
  const base::Ref<MatchSummary> summary = runMatchResult->summary;
  const auto size = content->mode->teamSize;
  const auto team = [&](double first) {
    const auto out = base::make<TeamOutcome>({.price = {}, .kills = 0, .deaths = 0, .casts = 0, .lastHits = 0, .earned = 0, .finalPrice = 0});
    for (double k = 0; k < job->sampleMinutes.length(); k++) {
      const auto s = summary->priceSamples.get(k);
      if (!s) {
        out->price.push(-1);
        continue;
      }
      double sum = 0;
      for (double seat = first; seat < first + size; seat++) sum += s->prices[seat];
      out->price.push(sum / size);
    }
    for (double seat = first; seat < first + size; seat++) {
      const auto p = summary->players[seat];
      out->kills += p->kills / size;
      out->deaths += p->deaths / size;
      out->casts += p->casts / size;
      out->lastHits += p->lastHits / size;
      out->earned += p->creditsEarned / size;
      out->finalPrice += p->buildPrice / size;
    }
    return out;
  };
  const auto winner = summary->winner == "A"      ? MatchOutcomeWinner::A
                      : summary->winner == "B"    ? MatchOutcomeWinner::B
                      : summary->winner == "draw" ? MatchOutcomeWinner::draw
                                                  : MatchOutcomeWinner::none;
  const auto out = base::make<MatchOutcome>(
      {.winner = winner, .minutes = summary->durationSeconds / 60, .a = team(0), .b = team(size), .wallSeconds = summary->wallSeconds});
  if (summary->telemetry) out->telemetry = summary->telemetry;
  return out;
}

}  // namespace cl::league
