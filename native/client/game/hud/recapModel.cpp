#include "client/game/hud/recapModel.h"

#include "client/game/hud/formatModel.h"
#include "client/game/hud/teamsModel.h"
#include "sim/types.h"

namespace cl::client {

namespace {
struct SourceResult;
}

static base::Record<std::string> sourceNames();
static base::Ref<SourceResult> source(base::Ref<sim::PlayerView> view, base::Array<base::Ref<protocol::RosterEntry>> roster,
                                      base::Null<double> handle);
static base::Ref<Hit> toHit(base::Ref<sim::PlayerView> view, base::Array<base::Ref<protocol::RosterEntry>> roster,
                            base::Ref<sim::ViewEventDamage> event);

static base::Record<std::string> sourceNames() {
  static thread_local const base::Record<std::string> value = {
      {"basicAttack", "Basic attack"},
      {"program", "Program"},
      {"daemon", "On-hit Daemon"},
      {"dot", "Damage over time"},
      {"summon", "Summon"},
      {"reflect", "Reflected damage"},
      {"world", "Environment"},
      {"structure", "Structure attack"},
      {"drone", "Drone attack"},
      {"neutral", "Camp attack"},
  };
  return value;
}

namespace {
struct SourceResult {
  std::string name;
  base::Null<sim::ViewTeam> team;
  double seat;
};
CL_FIELDS(SourceResult, name, team, seat);
}  // namespace

static base::Ref<SourceResult> source(base::Ref<sim::PlayerView> view, base::Array<base::Ref<protocol::RosterEntry>> roster,
                                      base::Null<double> handle) {
  if (handle == base::none) return base::make<SourceResult>({.name = "Unseen attacker", .team = base::none, .seat = -1});
  const auto entity = view->entities.find([&](auto candidate) { return candidate->id == *handle; });
  if (entity && entity->kind == sim::EntityViewKind::operative)
    return base::make<SourceResult>(
        {.name = playerName(roster.map([](auto entry) { return base::make<PlayerNameRoster>({.seat = entry->seat, .name = entry->name}); }),
                            entity->seat),
         .team = entity->team,
         .seat = entity->seat});
  if (entity && entity->kind == sim::EntityViewKind::drone)
    return base::make<SourceResult>({.name = base::cat(entity->subtype, " Drone"), .team = entity->team, .seat = -1});
  if (entity && entity->kind == sim::EntityViewKind::neutral)
    return base::make<SourceResult>({.name = base::cat("Camp · ", entity->subtype), .team = entity->team, .seat = -1});
  const auto structure = view->structures.find([&](auto candidate) { return candidate->id == *handle; });
  if (structure)
    return base::make<SourceResult>(
        {.name = structureName(structure->kind), .team = base::enumFrom<sim::ViewTeam>(base::str(structure->team)), .seat = -1});
  return base::make<SourceResult>(
      {.name = entity ? base::str(entity->kind) : "Unknown", .team = entity ? base::Null<sim::ViewTeam>(entity->team) : base::none, .seat = -1});
}

static base::Ref<Hit> toHit(base::Ref<sim::PlayerView> view, base::Array<base::Ref<protocol::RosterEntry>> roster,
                            base::Ref<sim::ViewEventDamage> event) {
  const auto attacker = source(view, roster, event->attacker);
  const auto player = view->players.find([&](auto p) { return p->seat == attacker->seat; });
  const auto def = player ? player->build->programs.find(
                                [&](auto program) { return event->program.has() && event->program->has() && program->id == **event->program; })
                          : base::Opt<base::Ref<sim::ProgramDef>>{};
  const std::string suffix = event->sourceKind == sim::SourceKind::dot      ? " (over time)"
                             : event->sourceKind == sim::SourceKind::daemon ? " (on hit)"
                                                                            : "";
  return base::make<Hit>({
      .tick = event->tick,
      .who = attacker->name,
      .team = attacker->team,
      .with = event->program.has() && event->program->has() && !(**event->program).empty()
                  ? base::cat(def && def->name.has() ? *def->name : **event->program, suffix)
                  : sourceNames().get(base::str(event->sourceKind)).orElse(base::str(event->sourceKind)),
      .amount = event->amount,
      .absorbed = event->absorbed.orElse(0),
      .type = event->damageType,
  });
}

base::Array<base::Ref<Hit>> recentHits(base::Array<base::Ref<Hit>> previous, base::Ref<sim::PlayerView> view,
                                       base::Array<base::Ref<protocol::RosterEntry>> roster, base::Array<sim::ViewEvent> events, double tickRate) {
  const auto hits = events.flatMap([&](sim::ViewEvent event) {
    const auto damage = event.tryAs<sim::ViewEventDamage>();
    return damage && damage->target == view->self->id ? base::Array<base::Ref<Hit>>{toHit(view, roster, *damage)} : base::Array<base::Ref<Hit>>{};
  });
  return previous.concat(hits).filter([&](auto hit) { return hit->tick >= view->tick - tickRate * 15; });
}

namespace {
struct RecapModelGroup : Hit {
  double hits;
};
CL_FIELDS_EXTENDS(RecapModelGroup, Hit, hits);
}  // namespace

base::Ref<RecapModelResult> recapModel(base::Array<base::Ref<Hit>> rows, double tick, double tickRate) {
  const auto total = rows.reduce([](double sum, auto hit) { return sum + hit->amount; }, 0.0);
  base::Map<std::string, base::Ref<RecapModelGroup>> groups;
  for (const auto& hit : rows) {
    const auto key = base::stringify(base::Array<base::Json>{hit->who, hit->with, base::toJson(hit->type), base::toJson(hit->team)});
    const auto group = groups.get(key);
    if (group) {
      group->amount += hit->amount;
      group->hits++;
    } else {
      groups.set(key, base::make<RecapModelGroup>({*hit, 1}));
    }
  }
  const auto last = rows.at(-1);
  const auto lastTick = last ? last->tick : tick;
  return base::make<RecapModelResult>({
      .total = numberFormat()->format(base::round(total)),
      .groups = groups.values().toArray().sort([](auto a, auto b) { return b->amount - a->amount; }).map([&](auto group) {
        return base::make<RecapModelResultGroups>(
            {*group, group->hits, numberFormat()->format(base::round(group->amount)), fraction(group->amount, total)});
      }),
      .timeline = rows.slice(-12).map([&](auto hit) {
        return base::make<RecapModelResultTimeline>(
            {*hit, base::cat(hit->tick < lastTick ? "−" : "", base::toFixed((lastTick - hit->tick) / tickRate, 1), "s"),
             base::cat(numberFormat()->format(base::round(hit->amount)),
                       hit->absorbed > 0 ? base::cat(" (+", base::round(hit->absorbed), " shield)") : "")});
      }),
  });
}

}  // namespace cl::client
