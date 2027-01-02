#include "protocol/windowViews.h"

#include "protocol/jsonLike.h"
#include "sim/view/view.h"

namespace cl::protocol {

namespace {

/** A number of a view: rounded as the wire rounds it, or only without the sign of -0, which JSON does not carry. */
double canonical(double v, bool round) {
  return round ? roundNumber(v) : v == 0 ? 0 : v;
}

/** copyViewData without its lists of keys. */
base::Json copyJson(const base::Json& value, bool round) {
  if (const double* number = value.ifNumber()) return canonical(*number, round);
  if (const auto* list = value.ifArray()) {
    const base::JsonArray out;
    for (const auto& element : list->peek()) out.push(copyJson(element, round));
    return out;
  }
  if (const auto* object = value.ifObject()) {
    const base::JsonObject out;
    object->eachEntry([&](const std::string& key, const base::Json& member) {
      out.set(key, copyJson(member, round));
      return true;
    });
    return out;
  }
  return value;
}

/** fromJson(copyViewData(toJson(value), round)), field by field without the JSON in between. */
template <class T>
T copyValue(const T& value, bool round, const ShownDefinitions& definitions) {
  if constexpr (std::same_as<T, double>) {
    return canonical(value, round);
  } else if constexpr (std::same_as<T, bool> || std::same_as<T, std::string> || base::NamedEnum<T>) {
    return value;
  } else if constexpr (std::same_as<T, base::Json>) {
    return copyJson(value, round);
  } else if constexpr (base::IsMaybe<T>::value) {
    if (!value.has()) return base::none;
    return T(copyValue<typename T::Value>(*value, round, definitions));
  } else if constexpr (std::same_as<T, base::Ref<sim::ProgramDef>>) {
    return definitions.copyOf(value);
  } else if constexpr (std::same_as<T, base::Ref<sim::BuildView>>) {
    // A build is an input to the price and is never rounded (wireView).
    return base::make<sim::BuildView>(
        {.augments = copyValue(value->augments, false, definitions), .programs = copyValue(value->programs, false, definitions)});
  } else if constexpr (base::detail::IsRef<T>::value) {
    const auto out = base::make<typename base::detail::IsRef<T>::Target>(*value);
    clEachField(*out, [&](std::string_view, auto& field) { field = copyValue(std::as_const(field), round, definitions); });
    return out;
  } else if constexpr (base::detail::IsUnion<T>::value) {
    return value.visit([&](const auto& alternative) -> T { return copyValue(alternative, round, definitions); });
  } else if constexpr (base::detail::IsArray<T>::value) {
    T out;
    for (const auto& element : value.peek()) out.push(copyValue<typename T::Element>(element, round, definitions));
    return out;
  } else if constexpr (base::detail::IsRecord<T>::value) {
    T out;
    for (const auto& key : value.keys()) out.set(key, copyValue(value[key], round, definitions));
    return out;
  } else {
    static_assert(false, "copyValue: a kind of field no view has had so far");
  }
}

base::Json buildJson(const base::Ref<sim::BuildView>& build, const ShownDefinitions& definitions) {
  const base::JsonArray programs;
  for (const auto& def : build->programs.peek()) programs.push(definitions.jsonOf(def));
  return base::JsonObject{{"augments", base::toJson(build->augments)}, {"programs", programs}};
}

base::Ref<sim::BuildView> noBuild() {
  return base::make<sim::BuildView>({.augments = {}, .programs = {}});
}

/** A player as wireView writes it: the build goes last. */
base::Json playerJson(const base::Ref<sim::PlayerInfo>& player, const ShownDefinitions& definitions) {
  const auto rest = base::make<sim::PlayerInfo>(*player);
  rest->build = noBuild();
  const auto out = base::toJson(rest).asObject();
  out.del("build");
  out.set("build", buildJson(player->build, definitions));
  return out;
}

/** The own Operative as wireView writes it: the build and the Programs go last. */
base::Json selfJson(const base::Ref<sim::SelfView>& self, const ShownDefinitions& definitions) {
  const auto rest = base::make<sim::SelfView>(*self);
  rest->build = noBuild();
  rest->programs = {};
  const auto out = base::toJson(rest).asObject();
  out.del("build");
  out.del("programs");
  out.set("build", buildJson(self->build, definitions));
  const base::JsonArray programs;
  for (const auto& program : self->programs.peek()) {
    const auto state = base::make<sim::ProgramStateView>(*program);
    state->borrowed = base::none;
    const auto json = base::toJson(state).asObject();
    if (program->borrowed.has()) json.set("borrowed", *program->borrowed ? definitions.jsonOf(**program->borrowed) : base::Json(nullptr));
    programs.push(json);
  }
  out.set("programs", programs);
  return out;
}

/** toJson(entities), with the objects of `before` for those that did not change. Both are in the order of the handles. */
base::JsonArray entitiesLike(const base::Array<base::Ref<sim::EntityView>>& entities, const base::Null<base::JsonArray>& before) {
  const base::JsonArray out;
  double at = 0;
  for (const auto& e : entities.peek()) {
    while (before.has() && at < before->length() && (*before)[at]["id"].asNumber() < e->id) at++;
    const bool same = before.has() && at < before->length() && sameAsJson(e, (*before)[at]);
    out.push(same ? (*before)[at] : base::toJson(e));
  }
  return out;
}

/** The same for the structures, which stand in the map's order. */
base::JsonArray structuresLike(const base::Array<base::Ref<sim::StructureView>>& structures, const base::Null<base::JsonArray>& before) {
  const base::JsonArray out;
  for (double i = 0; i < structures.length(); i++) {
    const base::Json old = before.has() ? before->get(i).orElse(base::Json{}) : base::Json{};
    out.push(sameAsJson(structures[i], old) ? old : base::toJson(structures[i]));
  }
  return out;
}

/** As seatEventsOf does it for a seat with events of its own. */
void sortByTick(const base::Array<sim::ViewEvent>& events) {
  events.sort([](sim::ViewEvent a, sim::ViewEvent b) { return CL_GET(a, tick) - CL_GET(b, tick); });
}

}  // namespace

base::Ref<sim::ProgramDef> ShownDefinitions::copyOf(const base::Ref<sim::ProgramDef>& def) const {
  if (const auto known = copies.get(def)) return *known;
  const auto copy =
      base::make<sim::ProgramDef>({.id = def->id, .name = def->name, .proc = copyValue(def->proc, false, *this), .root = copyJson(def->root, false)});
  // Before anybody gets the copy, and without sharing the parameter bags in it.
  texts.set(copy, copyJson(base::toJson(copy), false));
  copies.set(def, copy);
  return copy;
}

base::Json ShownDefinitions::jsonOf(const base::Ref<sim::ProgramDef>& copy) const {
  const auto known = texts.get(copy);
  if (!known.has()) throw base::Error(base::cat("views: the definition ", copy->id, " is not a copy made here"));
  return *known;
}

WindowViews::Team& WindowViews::team(double index) {
  Team& t = teams[index == 0 ? 0 : 1];
  if (t.tick == world->tick) return t;
  t = Team{};
  t.raw = sim::buildTeamView(ctx, world, index);
  t.tick = world->tick;
  return t;
}

base::Ref<sim::TeamView> WindowViews::rounded(const Team& t) {
  const auto out = copyValue(t.raw, true, *definitions);
  // Handles are the team's own numbering; sorting by them drops the order of creation.
  out->entities.sort([](const base::Ref<sim::EntityView>& a, const base::Ref<sim::EntityView>& b) { return a->id - b->id; });
  sortByTick(out->events);
  return out;
}

base::JsonObject WindowViews::json(Team& t) {
  if (t.json) return *t.json;
  t.forPeople = rounded(t);
  const auto& v = t.forPeople;
  const base::JsonArray players;
  for (const auto& player : v->players.peek()) players.push(playerJson(player, *definitions));
  auto& shown = definitions->shown[&t == &teams[0] ? 0 : 1];
  shown.entities = entitiesLike(v->entities, shown.entities);
  shown.structures = structuresLike(v->structures, shown.structures);
  t.json = base::JsonObject{{"tick", v->tick},
                            {"window", v->window},
                            {"timeSeconds", v->timeSeconds},
                            {"team", base::toJson(v->team)},
                            {"winner", base::toJson(v->winner)},
                            {"entities", *shown.entities},
                            {"structures", *shown.structures},
                            {"zones", base::toJson(v->zones)},
                            {"objectives", base::toJson(v->objectives)},
                            {"players", players}};
  return *t.json;
}

base::Ref<sim::SelfView> WindowViews::self(double seat) {
  return copyValue(sim::buildSelfView(ctx, world, seat), true, *definitions);
}

base::Array<sim::ViewEvent> WindowViews::events(const Team& t, const base::Ref<sim::TeamView>& shown, double seat) {
  if (world->seatEvents[seat].length() == 0) return shown->events.slice();
  return copyValue(sim::seatEventsOf(world, t.raw, seat), true, *definitions);
}

base::Ref<WireViewResult> WindowViews::wire(double seat) {
  Team& t = team(world->players[seat]->team);
  const Snapshot snapshot;
  json(t).eachEntry([&](const std::string& key, const base::Json& value) {
    if (key == "players") {
      // Their place in the order of wireView's keys.
      snapshot.set("seat", seat);
      snapshot.set("self", selfJson(self(seat), *definitions));
    }
    snapshot.set(key, value);
    return true;
  });
  return base::make<WireViewResult>({.snapshot = snapshot, .events = events(t, t.forPeople, seat)});
}

void WindowViews::prepare(double seat) {
  json(team(world->players[seat]->team));
}

base::Ref<sim::PlayerView> WindowViews::forBot(double seat) {
  Team& t = team(world->players[seat]->team);
  if (!t.forBots && t.json) {
    // The JSON is written: of the records it was written from only the events are still sent. The bots can have the rest.
    t.forBots = base::make<sim::TeamView>(*t.forPeople);
    t.forBots->events = copyValue(t.raw->events, true, *definitions);
    sortByTick(t.forBots->events);
  } else if (!t.forBots) {
    t.forBots = rounded(t);
  }
  const auto view = base::make<sim::PlayerView>({*t.forBots, seat, self(seat)});
  view->players = view->players.slice();
  view->entities = view->entities.slice();
  view->structures = view->structures.slice();
  view->zones = view->zones.slice();
  view->objectives = view->objectives.slice();
  view->events = events(t, t.forBots, seat);
  return view;
}

}  // namespace cl::protocol
