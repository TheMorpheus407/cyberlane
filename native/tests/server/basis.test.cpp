// What matches share (basis.h): a match on a shared basis plays as one that made its own, whatever ran on it before or
// runs beside it, and nobody writes to it.
#include "server/basis.h"

#include <filesystem>
#include <string>

#include "base/test.h"
#include "server/catalog.h"
#include "server/match.h"
#include "sim/pricing/price.h"
#include "sim/pricing/stats.h"
#include "sim/systems/hashState.h"
#include "sim/systems/transaction.h"
#include "tests/server/clock.h"

namespace cl::server {

namespace {

struct Match {
  base::Ref<LiveMatch> live;
  /** Everything the human seats were sent. */
  base::Array<std::string> sent;
};

/** A match of the mode's bots, with a person who does nothing on the seats of `humans`. */
Match begin(base::Ref<league::MatchContent> content, base::Opt<base::Ref<MatchBasis>> basis, double seed, base::Array<double> humans) {
  const auto roster = content->mode->defaultBots.orElse({});
  const base::Array<SeatPlan> seats;
  for (double seat = 0; seat < content->mode->teamSize * 2; seat++) {
    const auto spec = roster[base::mod(seat, roster.length())];
    if (humans.includes(seat))
      seats.push(base::make<SeatPlanHuman>({}));
    else
      seats.push(base::make<SeatPlanBot>({.bot = spec->type, .lane = spec->lane}));
  }
  const base::Array<std::string> sent;
  const auto live = base::create<LiveMatch>(base::make<LiveMatchOptions>({
      .content = content,
      .basis = basis,
      .seed = seed,
      .seats = seats,
      .clock = base::Ref<MatchClock>(base::create<ManualClock>()),
      .onView =
          [sent](double seat, protocol::Snapshot snapshot, base::Array<sim::ViewEvent> events) {
            sent.push(base::cat(seat, " ", base::stringify(snapshot), base::stringify(base::toJson(events))));
          },
  }));
  live->start();
  return {.live = live, .sent = sent};
}

void check(const Match& got, const Match& want, const std::string& what) {
  test::equal(sim::hashWorld(got.live->world), sim::hashWorld(want.live->world), what);
  test::equal(got.live->stats->commands, want.live->stats->commands, what);
  test::equal(got.sent.length(), want.sent.length(), what);
  for (double i = 0; i < got.sent.length(); i++) test::equal(got.sent[i], want.sent[i], what);
}

std::string programText(base::Ref<sim::CompiledProgram> prog) {
  std::string text = base::cat(base::stringify(base::toJson(prog->def)), base::stringify(base::toJson(prog->cost)), prog->maxCharges, prog->kind);
  for (const auto& node : prog->nodes) text += base::stringify(base::Json(node->p));
  return text;
}

/** Everything in a context that a match could write to by mistake. */
std::string contextText(base::Ref<sim::MatchContext> ctx) {
  std::string text = base::stringify(base::JsonArray{
      base::toJson(ctx->map), base::toJson(ctx->balance), base::toJson(ctx->mode), base::toJson(ctx->grid), base::toJson(ctx->bases),
      base::toJson(ctx->routes), base::toJson(ctx->pricingData), base::toJson(ctx->pricing->coefficients), base::toJson(ctx->rules->structures),
      base::toJson(ctx->rules->augments), base::toJson(ctx->rules->credits), base::toJson(ctx->rules->programs)});
  for (const auto& programs : ctx->buffPrograms.values())
    for (const auto& prog : programs) text += programText(prog);
  for (const auto& prog : sim::innatePrograms(ctx->rules)) text += programText(prog);
  return text;
}

std::string botsText(base::Ref<MatchBasis> basis) {
  return base::stringify(base::toJson(basis->map)) + base::stringify(base::toJson(basis->balance)) + base::stringify(base::toJson(basis->mode)) +
         base::stringify(base::toJson(basis->pricing));
}

}  // namespace

CL_TEST("basis: matches one after the other and side by side play as matches with a basis of their own") {
  for (const auto& [mode, map, ticks] :
       base::Array<std::tuple<std::string, std::string, double>>{{"1v1", "backstreet", 1800}, {"4v4", "district", 1500}}) {
    const auto content = league::loadContent(map, mode);
    const auto basis = createMatchBasis(content);
    const auto context = contextText(basis->ctx);
    const auto bots = botsText(basis);
    const base::Array<double> humans{mode == "1v1" ? 1.0 : 5.0};
    const auto ownA = begin(content, base::none, 7, humans);
    const auto ownB = begin(content, base::none, 8, {});
    ownA.live->advance(ticks);
    ownB.live->advance(ticks);
    const auto sharedA = begin(content, basis, 7, humans);
    const auto sharedB = begin(content, basis, 8, {});
    for (double t = 0; t < ticks; t += 3) {
      sharedA.live->advance(3);
      sharedB.live->advance(3);
    }
    check(sharedA, ownA, "beside another match");
    check(sharedB, ownB, "beside another match");
    const auto later = begin(content, basis, 7, humans);
    later.live->advance(ticks);
    check(later, ownA, "after other matches");
    test::equal(contextText(basis->ctx) == context, true, "the rules' part is unchanged");
    test::equal(botsText(basis) == bots, true, "the bots' part is unchanged");
    test::equal(contextText(sim::createContext(content->map, content->balance, content->mode, content->pricing)) == context, true, "and the content");
    test::ok(ownA.live->stats->commands > 20, base::cat("the bots played: ", ownA.live->stats->commands));
    // A running match and its clock hold each other.
    for (const auto& match : {ownA, ownB, sharedA, sharedB, later}) match.live->stop();
  }
}

CL_TEST("basis: the catalog builds it once per mode and map, from its own content") {
  const auto catalog = base::create<ContentCatalog>();
  const auto basis = catalog->basis("1v1", "backstreet");
  test::ok(catalog->basis("1v1", "backstreet") == basis);
  test::ok(basis->content == catalog->load("1v1", "backstreet"));
  test::ok(basis->ctx->map != basis->map, "the bots' copy is not what the rules read");
  test::ok(basis->ctx->balance != basis->balance);
  test::throws([&] { begin(league::loadContent("backstreet", "1v1"), basis, 1, {}); }, "other content");
}

CL_TEST("shared preview: remembers what it was asked and answers as a preview that does not") {
  const auto basis = createMatchBasis(league::loadContent("backstreet", "1v1"));
  const auto ctx = basis->ctx;
  const auto plain = sim::createPreview(basis->balance, basis->pricing, ctx->windowTicks, ctx->teamSize);
  const auto text = [](const base::Null<base::Ref<sim::CatalogueStep>>& step) {
    return step ? base::stringify(base::toJson(*step)) : std::string("none");
  };
  // A build that grows step by step through the whole catalogue, asked twice, with more questions than are remembered.
  auto build = base::make<sim::BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<sim::ProgramDef>>{}});
  double steps = 0;
  double grown = 0;
  for (double round = 0; round < 8; round++) {
    const auto offered = plain->catalogue(build)->steps;
    for (double i = round; i < offered.length(); i += 9) {
      const auto id = offered[i]->id;
      const auto want = plain->findStep(build, id);
      const auto first = basis->preview->findStep(build, id);
      test::equal(text(first), text(want), id);
      const auto again = basis->preview->findStep(base::deepClone(build), id);
      test::equal(text(again), text(want), id);
      test::ok(!first || *again == *first, "the second answer is the first");
      if (want) test::equal(basis->preview->price(base::toJson((*want)->build)), plain->price(base::toJson((*want)->build)), id);
      steps++;
    }
    test::equal(text(basis->preview->findStep(build, "stat:nothing:up")), "none");
    test::equal(text(basis->preview->findStep(build, "stat:nothing:up")), "none");
    const auto next = offered.find([&](base::Ref<sim::CatalogueStep> s) {
      return round == 0 ? base::startsWith(s->id, "add:") : base::startsWith(s->id, "stat:") && base::endsWith(s->id, ":up");
    });
    if (next) {
      build = next->build;
      grown++;
    }
  }
  test::ok(steps > 128 && grown == 8, base::cat(steps, " questions, ", grown, " builds"));
  test::equal(basis->preview->price(base::JsonObject{{"augments", base::JsonObject{{"nothing", 1}}}, {"programs", base::JsonArray{}}}), -1);
  test::equal(basis->preview->price(base::JsonObject{{"augments", base::JsonObject{{"nothing", base::NaN}}}, {"programs", base::JsonArray{}}}), -1);
}

}  // namespace cl::server
