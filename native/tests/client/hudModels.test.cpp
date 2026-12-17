#include "base/test.h"
#include "client/frame/interface.h"
#include "client/frame/orders.h"
#include "client/game/hud/actionBarModel.h"
#include "client/game/hud/announcementsModel.h"
#include "client/game/hud/creditFeedbackModel.h"
#include "client/game/hud/messageModel.h"
#include "client/game/hud/minimapModel.h"
#include "client/game/hud/operativeModel.h"
#include "client/game/hud/recapModel.h"
#include "client/game/hud/scoreboardModel.h"
#include "client/game/hud/scriptChipModel.h"
#include "client/game/hud/teamsModel.h"
#include "client/keybindings.h"
#include "client/match/match.h"
#include "client/programs/describe.h"
#include "client/programs/model.h"
#include "client/programs/visual.h"
#include "client/scripts/runtimeView.h"
#include "client/seam/seamFrame.h"
#include "client/shop/programIds.h"
#include "league/content.h"
#include "protocol/messages.h"
#include "protocol/snapshot.h"
#include "sim/programs/scaling.h"
#include "sim/systems/events.h"
#include "sim/systems/transaction.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "tests/sim/helpers.h"

namespace cl::client {

static std::tuple<base::Ref<sim::Scene>, base::Ref<sim::PlayerView>> matchView();

static base::Array<base::Ref<protocol::RosterEntry>> roster() {
  static thread_local const base::Array<base::Ref<protocol::RosterEntry>> value{
      base::make<protocol::RosterEntry>(
          {.seat = 0, .team = sim::TeamName::A, .name = "Player", .bot = base::none, .figure = protocol::FigureId::hush}),
      base::make<protocol::RosterEntry>({.seat = 1, .team = sim::TeamName::B, .name = "Rival", .bot = "tank", .figure = protocol::FigureId::lux}),
  };
  return value;
}

static std::tuple<base::Ref<sim::Scene>, base::Ref<sim::PlayerView>> matchView() {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.teamSize = 1}));
  return {s, sim::buildPlayerView(s->ctx, s->world, 0)};
}

CL_TEST("Program slot assignment fills holes without moving equipped Programs") {
  const base::Array<base::Null<std::string>> old{"alpha", base::none, "delta", "removed"};
  test::deepEqual(assignSlots(old, {"delta", "omega", "alpha", "next", "spare"}),
                  base::Array<base::Null<std::string>>{"alpha", "omega", "delta", "next"});
  test::deepEqual(old, base::Array<base::Null<std::string>>{"alpha", base::none, "delta", "removed"});
}

CL_TEST("the visible layer derives lock, next charge, costs and recast from client readiness") {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.uplink = true}));
  const auto book = base::create<ProgramBook>(s->ctx->balance);
  const auto def = starterProgram("test-program");
  s->world->players[0]->credits = 10000;
  test::equal(
      sim::commitBuild(s->ctx, s->world, 0, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(def)}}})->ok,
      true);
  const auto self = sim::buildPlayerView(s->ctx, s->world, 0)->self;
  const base::Null<base::Ref<sim::ProgramDef>> uplink = book->uplink ? book->uplink->def : base::Ref<sim::ProgramDef>{};
  test::ok(uplink);
  self->programs = self->programs.map([&](auto state) {
    if (state->id != def->id) return state;
    const auto copy = base::make<sim::ProgramStateView>(*state);
    copy->charges = 1;
    copy->fill = .55;
    copy->maxCharges = 2;
    return copy;
  });
  const auto slots = base::Array<base::Null<std::string>>::filled(24, base::none);
  slots.set(12, def->id);
  struct Visuals : VisualSource {
    base::Ref<ProgramBook> book;
    explicit Visuals(base::Ref<ProgramBook> book) : book(book) {}
    base::Null<base::Ref<ProgramVisual>> of(base::Ref<sim::ProgramDef> program) override {
      const auto info = book->info(base::toJson(program));
      if (!info) return base::none;
      return base::make<ProgramVisual>({.info = *info,
                                        .desc = describeProgram(info->prog),
                                        .icon = base::make<ProgramVisualIcon>({.set = IconSet::attack, .tile = 0, .url = "/icon.png", .filter = ""}),
                                        .alone = base::none});
    }
  };
  const auto results = actionBarModel(
      self, slots, uplink, 1, [](Action action) { return DEFAULT_BINDINGS()[action]->code; }, base::create<Visuals>(book),
      [&](std::string id) {
        if (id == def->id)
          return base::make<SlotStatus>(
              {.lock = SlotLockValue::noEnergy,
               .charges = 0,
               .stage = base::Null<base::Ref<SlotStatusStage>>(base::make<SlotStatusStage>({.next = 2, .of = 3, .left = .5, .total = 2}))});
        return base::make<SlotStatus>({.lock = SlotLockValue::noCharge});
      },
      12, base::Array<double>::filled(12, 0).concat({260}), 20, 12);
  test::equal(results->layer, "Shift layer");
  test::equal(results->visible.length(), 12);
  const auto equipped = results->visible[0]->program;
  test::ok(equipped);
  test::deepEqual(base::JsonArray{equipped->lockText, equipped->charges, base::toJson(equipped->recharge), equipped->cost},
                  base::JsonArray{"EN", "0", 0, "30 BW"});
  test::deepEqual(equipped->stage, base::make<SlotModelResultProgramStage>({.label = "2/3 0.5s", .fill = .25}));
  test::equal(equipped->aiming && equipped->flash, true);
  test::equal(results->innate->key, "KeyB");
  test::equal(results->tooltip->innate, true);
  test::equal(results->visible[1]->program, base::none);
}

CL_TEST("the team strip reports known respawns and mirrors public structure changes without inferring health") {
  const auto [s, view] = matchView();
  const auto gate = view->structures.find([](auto s) { return s->team == sim::TeamName::B && s->kind == "gate"; });
  const auto core = view->structures.find([](auto s) { return s->team == sim::TeamName::B && s->kind == "core"; });
  test::ok(gate && core);
  const auto staged = base::make<sim::PlayerView>(*view);
  staged->tick = 100;
  staged->players = view->players.map([](auto p) {
    if (p->team != sim::TeamName::B) return p;
    const auto copy = base::make<sim::PlayerInfo>(*p);
    copy->kills = 2;
    copy->deaths = 1;
    return copy;
  });
  staged->structures = view->structures.map([&](auto s) {
    if (s->id == gate->id) {
      const auto copy = base::make<sim::StructureView>(*s);
      copy->status = sim::StructureViewStatus::down;
      copy->backOnlineTick = 310;
      return copy;
    }
    if (s->id == core->id) {
      const auto copy = base::make<sim::StructureView>(*s);
      copy->vulnerable = true;
      copy->integrity = base::none;
      return copy;
    }
    return s;
  });
  const auto match = base::make<TeamStripModelMatch>({.roster = roster(), .tickRate = 30});
  const auto model = teamStripModel(staged, match, {{1, 220}});
  test::deepEqual(model.map([](auto side) { return side->name; }), base::Array<std::string>{"Allies", "Rivals"});
  test::equal(model[1]->score, 2);
  test::deepEqual(model[1]->players.map([](auto player) { return base::JsonArray{player->state, base::toJson(player->seconds)}; }),
                  base::Array<base::JsonArray>{base::JsonArray{"offline", 4}});
  const auto enemy = model[1]->structures.flatMap([](auto row) { return row; });
  test::equal(enemy.find([&](auto s) { return s->id == gate->mapId; })->seconds, 7);
  test::equal(enemy.find([&](auto s) { return s->id == core->mapId; })->state, TeamStripModelResultStructuresState::open);
  test::equal(enemy.find([&](auto s) { return s->id == core->mapId; })->health, base::none);
  test::equal(teamStripModel(staged, match)[1]->players[0]->state, "unknown");
  const auto later = base::make<sim::PlayerView>(*staged);
  later->tick = 220;
  test::equal(teamStripModel(later, match, {{1, 220}})[1]->players[0]->state, "alive");
}

CL_TEST("the banner queue preserves the current callout, promotes objectives and deduplicates repeated messages") {
  const auto banner = base::make<Banner>({.text = "First Node down", .team = sim::TeamName::A, .priority = 2});
  const auto gate = base::make<Banner>({.text = "Gate down", .team = sim::TeamName::B, .priority = 2});
  const auto core = base::make<Banner>({.text = "Core open", .team = sim::TeamName::B, .priority = 3});
  auto queue = advanceAnnouncements(emptyAnnouncements(), 100, banner);
  queue = advanceAnnouncements(queue, 150, gate);
  queue = advanceAnnouncements(queue, 160, core);
  queue = advanceAnnouncements(queue, 170, gate);
  test::equal(queue->active->banner, banner);
  test::deepEqual(queue->waiting, base::Array<base::Ref<Banner>>{core, gate});
  queue = advanceAnnouncements(queue, 2950);
  test::equal(queue->active->banner, core);
  queue = advanceAnnouncements(queue, 6000);
  test::equal(queue->active->banner, gate);
  test::equal(advanceAnnouncements(queue, 9000), emptyAnnouncements());
}

CL_TEST("first Node is announced once, and a Gate opening a Core yields both banners") {
  const auto [s, view] = matchView();
  const auto node = view->structures.find([](auto s) { return s->kind == "outer"; });
  const auto gate = view->structures.find([](auto s) { return s->kind == "gate"; });
  test::ok(node && gate);
  const auto original = objectiveBanners(base::make<ObjectiveBannerState>({.openCores = base::none, .firstNodeSeen = base::none}), view);
  test::deepEqual(original->banners, base::Array<base::Ref<Banner>>{});
  const auto firstView = base::make<sim::PlayerView>(*view);
  firstView->events = {base::make<sim::ViewEventStructure>({.tick = 1, .structure = node->id, .change = sim::StructureChange::destroyed})};
  const auto first = objectiveBanners(
      base::make<ObjectiveBannerState>({.openCores = original->state->openCores, .firstNodeSeen = original->state->firstNodeSeen}), firstView);
  test::match(first->banners[0]->text, "^First Node down");
  const auto secondView = base::make<sim::PlayerView>(*view);
  secondView->events = {base::make<sim::ViewEventStructure>({.tick = 2, .structure = gate->id, .change = sim::StructureChange::down})};
  secondView->structures = view->structures.map([&](auto s) {
    if (s->team != gate->team || s->kind != "core") return s;
    const auto copy = base::make<sim::StructureView>(*s);
    copy->vulnerable = true;
    return copy;
  });
  const auto second = objectiveBanners(
      base::make<ObjectiveBannerState>({.openCores = first->state->openCores, .firstNodeSeen = first->state->firstNodeSeen}), secondView);
  test::deepEqual(second->banners.map([](auto banner) { return banner->text; }), base::Array<std::string>{"Your Gate down", "Your Core open"});
  const auto reconnectView = base::make<sim::PlayerView>(*view);
  reconnectView->events = {};
  reconnectView->structures = view->structures.map([&](auto s) {
    if (s->id != node->id) return s;
    const auto copy = base::make<sim::StructureView>(*s);
    copy->status = sim::StructureViewStatus::destroyed;
    return copy;
  });
  const auto reconnect = objectiveBanners(base::make<ObjectiveBannerState>({.openCores = base::none, .firstNodeSeen = base::none}), reconnectView);
  test::equal(reconnect->state->firstNodeSeen, true);
}

CL_TEST("new feedback replaces ordinary messages and a script halt gets time to be read") {
  const auto noCharge = showMessage(base::none, "No charge", 100);
  const auto range = showMessage(noCharge, "Out of range", 250);
  test::equal(visibleMessage(range, 600), "Out of range");
  test::equal(visibleMessage(range, 1750), "");
  const auto halt = showMessage(range, "Script halted", 500, 5000, 1);
  test::equal(showMessage(halt, "Target not visible", 1000), halt);
  test::equal(std::get<std::string>(showMessage(halt, "Target not visible", 5500)->text), "Target not visible");
}

CL_TEST("live feedback updates while visible and can end before the toast expires") {
  std::string wait = "Needle ready in 2s";
  const auto message = showMessage(base::none, base::Fn<std::string()>([&] { return wait; }), 100);
  test::equal(visibleMessage(message, 100), "Needle ready in 2s");
  wait = "Needle ready in 1s";
  test::equal(visibleMessage(message, 300), "Needle ready in 1s");
  wait = "";
  test::equal(visibleMessage(message, 1000), "");
}

static base::Ref<RuntimeView> runtime() {
  static thread_local const auto value = base::make<RuntimeView>({.name = "Local script",
                                                                  .level = PackageLevel::noMovement,
                                                                  .hash = base::repeat("a", 64),
                                                                  .state = RuntimeState::running,
                                                                  .reason = base::none,
                                                                  .place = base::none,
                                                                  .paused = false,
                                                                  .domains = {{script::SwitchDomain::movement, false},
                                                                              {script::SwitchDomain::attack, true},
                                                                              {script::SwitchDomain::programs, true},
                                                                              {script::SwitchDomain::shop, true}},
                                                                  .switches = {{script::SwitchDomain::movement, false},
                                                                               {script::SwitchDomain::attack, true},
                                                                               {script::SwitchDomain::programs, true},
                                                                               {script::SwitchDomain::shop, false}},
                                                                  .hand = {script::SwitchDomain::attack},
                                                                  .handSeconds = .81,
                                                                  .stats = base::make<RuntimeStats>({.windows = 12,
                                                                                                     .answers = 12,
                                                                                                     .commands = 7,
                                                                                                     .lateAnswers = 1,
                                                                                                     .lateCommands = 1,
                                                                                                     .dropped = 0,
                                                                                                     .onTime = 4,
                                                                                                     .missed = 1,
                                                                                                     .answerMs = {2, 3, 4},
                                                                                                     .roundTripMs = {},
                                                                                                     .workerMs = {},
                                                                                                     .instructionsLast = 1000000,
                                                                                                     .instructionsPeak = 1100000,
                                                                                                     .memoryBytes = 1000}),
                                                                  .log = {"one", "two", "three", "four", "five", "six"}});
  return value;
}

CL_TEST("the script chip is absent until loaded, displays switches, and reports a halt once") {
  test::equal(scriptChipModel(base::none, false, false, "X")->panel, base::none);
  for (const auto& state : base::Array<RuntimeState>{RuntimeState::starting, RuntimeState::refused}) {
    const auto copy = base::make<RuntimeView>(*runtime());
    copy->state = state;
    test::equal(scriptChipModel(copy, false, false, "X")->panel, base::none);
  }
  const auto live = scriptChipModel(runtime(), false, false, "X");
  test::equal(live->panel->state, RuntimeState::running);
  test::equal(live->panel->load, .5);
  test::equal(live->panel->switches.find([](auto entry) { return entry->domain == script::SwitchDomain::movement; })->disabled, true);
  test::equal(live->panel->switches.find([](auto entry) { return entry->domain == script::SwitchDomain::shop; })->checked, false);
  test::deepEqual(live->panel->log, runtime()->log.slice(1));
  const auto pausedView = base::make<RuntimeView>(*runtime());
  pausedView->state = RuntimeState::paused;
  pausedView->paused = true;
  const auto paused = scriptChipModel(pausedView, false, false, "X");
  test::equal(paused->panel->pause, "Resume (X)");
  test::equal(paused->panel->hand, "");
  const auto halted = base::make<RuntimeView>(*runtime());
  halted->state = RuntimeState::halted;
  halted->reason = "Budget exceeded";
  halted->place = base::make<ErrorPlace>({.file = "main.lua", .line = 15, .text = "loop"});
  const auto initial = scriptChipModel(halted, false, false, "X");
  test::equal(initial->panel->state, RuntimeState::halted);
  test::match(initial->message.orElse(""), "Budget exceeded.*line 15");
  test::equal(scriptChipModel(halted, false, true, "X")->message, base::none);
  test::equal(scriptChipModel(runtime(), true, false, "X")->panel, base::none);
}

CL_TEST("Credit feedback uses a unit only if a corresponding visible event carries its handle") {
  const auto [s, view] = matchView();
  const auto rival = view->players.find([](auto player) { return player->team == sim::TeamName::B; });
  test::ok(rival);
  const sim::ViewEvent kill = base::make<sim::ViewEventKill>({.tick = 30, .victimSeat = rival->seat, .killerSeat = view->seat, .assistSeats = {}});
  const sim::ViewEvent payment = base::make<sim::ViewEventCredits>({.tick = 30, .amount = 120, .reason = "kill"});
  const sim::ViewEvent hit = base::make<sim::ViewEventCredits>({.tick = 30, .amount = 20, .reason = "lastHit"});
  const sim::ViewEvent lastHit = base::make<sim::ViewEventLastHit>(
      {.tick = 30, .target = 11, .kind = sim::ViewEventLastHitKind::drone, .subtype = "melee", .denied = false, .credits = 20});
  const base::Array<sim::ViewEvent> events{kill, payment, hit, lastHit};
  const auto paymentView = base::make<sim::PlayerView>(*view);
  paymentView->events = events;
  test::equal(*creditSources(paymentView, s->ctx->map).get(payment), base::none);
  const auto visibleView = base::make<sim::PlayerView>(*view);
  visibleView->events = events.concat({base::make<sim::ViewEventDeath>({.tick = 30, .entity = rival->entityId})});
  const auto visible = creditSources(visibleView, s->ctx->map);
  test::equal(std::get<double>(**visible.get(payment)), rival->entityId);
  test::equal(visible.has(hit), false);
  const auto hiddenView = base::make<sim::PlayerView>(*view);
  const auto hiddenHit = base::make<sim::ViewEventLastHit>(*lastHit.as<sim::ViewEventLastHit>());
  hiddenHit->target = base::none;
  hiddenView->events = {hit, hiddenHit};
  const auto hidden = creditSources(hiddenView, s->ctx->map);
  test::equal(hidden.has(hit), false);
}

CL_TEST("recap groups damage by type and attributes a hit from fog without naming an Operative") {
  const auto [s, view] = matchView();
  const auto hits = recentHits({}, view, roster(),
                               {base::make<sim::ViewEventDamage>({.tick = 0,
                                                                  .target = view->self->id,
                                                                  .attacker = base::none,
                                                                  .amount = 40,
                                                                  .damageType = sim::DamageType::tech,
                                                                  .sourceKind = sim::SourceKind::program,
                                                                  .absorbed = 10}),
                                base::make<sim::ViewEventDamage>({.tick = 0,
                                                                  .target = view->self->id,
                                                                  .attacker = base::none,
                                                                  .amount = 30,
                                                                  .damageType = sim::DamageType::kinetic,
                                                                  .sourceKind = sim::SourceKind::program})},
                               30);
  const auto model = recapModel(hits, 0, 30);
  test::equal(model->total, "70");
  test::equal(model->groups.length(), 2);
  test::deepEqual(model->groups.map([](auto hit) { return hit->who; }), base::Array<std::string>{"Unseen attacker", "Unseen attacker"});
  test::equal(model->timeline[0]->value, "40 (+10 shield)");
  const auto later = base::make<sim::PlayerView>(*view);
  later->tick = 460;
  test::equal(recentHits(hits, later, roster(), {}, 30).length(), 0);
}

CL_TEST("the minimap layers keep private position separate, faction markers visible and old pings out") {
  const auto [s, view] = matchView();
  const base::Array<base::Ref<MapPing>> pings{base::make<MapPing>({{.x = 1, .y = 1}, base::none, 0}),
                                              base::make<MapPing>({{.x = 2, .y = 2}, sim::TeamName::B, 2400})};
  const auto scope =
      minimapModel(view, base::make<MapPoint>({.x = 6, .y = 7}), {},
                   {base::make<MinimapMarkRelay>(
                       {.x = 22, .y = 2, .owner = base::none, .locked = true, .capturing = base::none, .progress = base::none, .opensIn = 70})},
                   pings, 2800);
  test::deepEqual(scope->self, base::make<MinimapModelResultSelf>({{.x = 6, .y = 7}, sim::TeamName::A}));
  test::equal(scope->structures.length(), view->structures.length());
  test::equal(CL_GET(scope->places[0], timer), "1:10");
  test::equal(scope->activePings.length(), 1);
  test::equal(scope->rings.length(), 1);
}

CL_TEST("the personal strip clamps resource fills, and the match result orders the score from your side") {
  const auto [s, view] = matchView();
  const auto self = base::make<sim::SelfView>(*view->self);
  self->integrity = 1.2;
  self->bandwidth = -1;
  self->energy = 9999;
  self->alive = false;
  self->respawnIn = 45;
  const auto operativeModel = hudOperativeModel;
  const auto operative = operativeModel(self, 2300, 30);
  test::equal(base::startsWith(operative->meters[0]->value, "2 /"), true);
  test::deepEqual(operative->meters.slice(1).map([](auto meter) { return meter->fill; }), base::Array<double>{0, 1});
  test::equal(operative->credits, "2,300");
  test::equal(operative->respawn, "Back online in 2s");
  const auto resultView = base::make<sim::PlayerView>(*view);
  resultView->team = sim::TeamName::B;
  resultView->winner = sim::TeamViewWinner::B;
  resultView->players = view->players.map([](auto p) {
    const auto copy = base::make<sim::PlayerInfo>(*p);
    copy->kills = p->team == sim::TeamName::B ? 5 : 1;
    return copy;
  });
  const auto result = resultModel(resultView);
  test::deepEqual(base::JsonArray{result->title, base::toJson(result->winnerLabel), result->score},
                  base::JsonArray{"Victory", "Allies secured the match", "5 – 1"});
}

CL_TEST("the result stage belongs to the local seat even when its team is second") {
  const auto player = base::make<ScoreboardModelResultRows>(
      {.name = "Guest", .own = false, .scores = {}, .credits = "0", .price = "0", .augments = "", .programs = {}});
  const auto rival = base::make<ScoreboardModelResultRows>(*player);
  rival->figure = protocol::FigureId::volty;
  const auto own = base::make<ScoreboardModelResultRows>(*player);
  own->own = true;
  own->figure = protocol::FigureId::hush;
  test::equal(localFigure({base::make<ScoreboardModelResult>({.team = sim::TeamName::A, .name = "Rivals", .rows = {rival}}),
                           base::make<ScoreboardModelResult>({.team = sim::TeamName::B, .name = "Allies", .rows = {own}})}),
              protocol::FigureId::hush);
  test::equal(localFigure({}), base::none);
}

CL_TEST("Interface emits every credit, last-hit and denied float on Frame::now without duplicating LastHit or obeying damageNumbers") {
  struct DummyLink : MatchLink {
    double seq = 0;
    double command(sim::Command) override { return ++seq; }
    double reserve() override { return ++seq; }
    void commandAs(double, sim::Command) override {}
  };
  struct DummyStore : Store {
    base::Null<std::string> get(std::string) override { return base::none; }
    void set(std::string, std::string) override {}
  };

  const auto [s, baseView] = matchView();
  const auto content = league::loadContent("district", "4v4");
  const auto start = base::make<protocol::MatchStart>({.modeId = "4v4",
                                                       .mapId = content->map->id,
                                                       .seat = 0,
                                                       .team = sim::TeamName::A,
                                                       .tickRate = 30,
                                                       .windowTicks = 3,
                                                       .map = content->map,
                                                       .balance = content->balance,
                                                       .mode = content->mode,
                                                       .roster = roster(),
                                                       .pricing = content->pricing,
                                                       .automation = protocol::AutomationLevelName::full});
  const auto match =
      base::create<Match>(start, base::create<DummyLink>(), base::make<MatchSettings>({.attackMoveClick = false, .lastHitMarker = true}));
  const auto orders = base::create<BuildOrders>(base::create<DummyStore>(), std::string("hush"));
  const auto iface = base::create<Interface>(start, match, orders, DEFAULT_AUDIO_SETTINGS());
  iface->damageNumbers = false;  // Credit floats must still show even when combat damage numbers are disabled.

  const auto encoder = base::create<protocol::ViewEncoder>();
  const auto rival = baseView->players.find([](auto p) { return p->team == sim::TeamName::B; });
  const auto enemyStruct = baseView->structures.find([](auto st) { return st->team == sim::TeamName::B; });
  const auto wreckerObj = content->map->objectives.find([](auto o) { return o->type == "wrecker"; });
  test::ok(rival && enemyStruct && wreckerObj);

  // Frame 1 at tick 0 (client clock 40,000 ms): seed lastPos for own Operative, rival, enemy Drone and neutral camp.
  const auto v0 = base::make<sim::PlayerView>(*baseView);
  v0->tick = 0;
  v0->timeSeconds = 0;
  v0->events = {};
  const auto proto = base::make<sim::EntityView>(*baseView->entities[0]);
  const auto rivalEnt = base::make<sim::EntityView>(*proto);
  rivalEnt->id = rival->entityId;
  rivalEnt->kind = sim::EntityViewKind::operative;
  rivalEnt->team = sim::ViewTeam::B;
  rivalEnt->seat = rival->seat;
  rivalEnt->x = 122.0;
  rivalEnt->y = 124.0;
  const auto droneEnt = base::make<sim::EntityView>(*proto);
  droneEnt->id = 901;
  droneEnt->kind = sim::EntityViewKind::drone;
  droneEnt->subtype = "melee";
  droneEnt->team = sim::ViewTeam::B;
  droneEnt->seat = -1;
  droneEnt->x = 120.0;
  droneEnt->y = 125.0;
  const auto campEnt = base::make<sim::EntityView>(*proto);
  campEnt->id = 902;
  campEnt->kind = sim::EntityViewKind::neutral;
  campEnt->subtype = "camp";
  campEnt->team = sim::ViewTeam::N;
  campEnt->seat = -1;
  campEnt->x = 80.0;
  campEnt->y = 40.0;
  v0->entities = baseView->entities.concat({rivalEnt, droneEnt, campEnt});

  const double t0 = 40000.0;
  match->startClock(t0, true);
  match->live = true;
  const auto w0 = protocol::wireView(v0);
  match->onMessage(encoder->message(w0->snapshot, w0->events), t0);
  const auto f0 = match->step(t0, 16.0);
  test::ok(f0.has());
  iface->frame(*f0, t0);

  // Frame 2 at tick 3 (client clock 40,100 ms): inject all 12 credit/last-hit cases at once.
  const auto v1 = base::make<sim::PlayerView>(*v0);
  v1->tick = 3;
  v1->timeSeconds = 0.1;
  v1->events = {
      // 1. Paid on-screen enemy Drone last hit (+ matching ViewEventCredits that must NOT duplicate).
      base::make<sim::ViewEventLastHit>(
          {.tick = 3, .target = 901.0, .kind = sim::ViewEventLastHitKind::drone, .subtype = "melee", .denied = false, .credits = 20}),
      base::make<sim::ViewEventCredits>({.tick = 3, .amount = 20, .reason = "lastHit"}),
      // 2. Paid unseen/fog enemy Drone last hit -> off-screen coordinate (-100000, -100000) for balance chip, NO duplicate.
      base::make<sim::ViewEventLastHit>(
          {.tick = 3, .target = base::none, .kind = sim::ViewEventLastHitKind::drone, .subtype = "melee", .denied = false, .credits = 24}),
      base::make<sim::ViewEventCredits>({.tick = 3, .amount = 24, .reason = "lastHit"}),
      // 3. Unpaid last hit -> "Last hit" (kind LastHit).
      base::make<sim::ViewEventLastHit>(
          {.tick = 3, .target = 901.0, .kind = sim::ViewEventLastHitKind::drone, .subtype = "melee", .denied = false, .credits = 0}),
      // 4. Denied own Drone -> "denied" (kind Denied, 900 ms, 1.6 m).
      base::make<sim::ViewEventLastHit>(
          {.tick = 3, .target = 901.0, .kind = sim::ViewEventLastHitKind::drone, .subtype = "melee", .denied = true, .credits = 0}),
      // 5. Seen neutral camp last hit (+ matching ViewEventCredits that must NOT duplicate).
      base::make<sim::ViewEventLastHit>(
          {.tick = 3, .target = 902.0, .kind = sim::ViewEventLastHitKind::neutral, .subtype = "camp", .denied = false, .credits = 60}),
      base::make<sim::ViewEventCredits>({.tick = 3, .amount = 60, .reason = "camp"}),
      // 6. Unseen neutral camp -> falls back to ViewEventCredits("camp") at own Operative (1.6 m).
      base::make<sim::ViewEventLastHit>(
          {.tick = 3, .target = base::none, .kind = sim::ViewEventLastHitKind::neutral, .subtype = "camp", .denied = false, .credits = 70}),
      base::make<sim::ViewEventCredits>({.tick = 3, .amount = 70, .reason = "camp"}),
      // 7. Operative kill -> +300 CR at rival position, height 3.05 m.
      base::make<sim::ViewEventDeath>({.tick = 3, .entity = rival->entityId}),
      base::make<sim::ViewEventKill>({.tick = 3, .victimSeat = rival->seat, .killerSeat = 0, .assistSeats = {}}),
      base::make<sim::ViewEventCredits>({.tick = 3, .amount = 300, .reason = "kill"}),
      // 8. Assist -> +150 CR at rival position, height 3.05 m.
      base::make<sim::ViewEventKill>({.tick = 3, .victimSeat = rival->seat, .killerSeat = 2, .assistSeats = {0}}),
      base::make<sim::ViewEventCredits>({.tick = 3, .amount = 150, .reason = "assist"}),
      // 9. Structure takedown -> +250 CR at structure position, height 1.6 m.
      base::make<sim::ViewEventStructure>({.tick = 3, .structure = enemyStruct->id, .change = sim::StructureChange::destroyed}),
      base::make<sim::ViewEventCredits>({.tick = 3, .amount = 250, .reason = "structure"}),
      // 10. Wrecker objective -> +400 CR at wrecker pit, height 3.8 m.
      base::make<sim::ViewEventObjective>({.tick = 3,
                                           .objective = sim::ViewEventObjectiveObjective::wrecker,
                                           .change = sim::ViewEventObjectiveChange::taken,
                                           .team = sim::TeamName::A,
                                           .lane = base::none}),
      base::make<sim::ViewEventCredits>({.tick = 3, .amount = 400, .reason = "wrecker"}),
      // 11. Denied-drone share -> +10 CR at own Operative, height 1.6 m.
      base::make<sim::ViewEventCredits>({.tick = 3, .amount = 10, .reason = "deniedDrone"}),
      // 12. Negative programCost -> must NOT emit any float.
      base::make<sim::ViewEventCredits>({.tick = 3, .amount = -50, .reason = "programCost"}),
  };
  const auto w1 = protocol::wireView(v1);
  match->onMessage(encoder->message(w1->snapshot, w1->events), t0 + 100.0);

  // Advance display clock past renderTick >= 3 (past interpolation delay) and capture the seam frame.
  const double tRender = t0 + 400.0;
  const auto f1 = match->step(tRender, 16.0);
  test::ok(f1.has());
  const auto ui = iface->frame(*f1, tRender);

  SeamFrame seam;
  const base::Json raw(
      base::JsonObject{{"screen", base::Json("Match")}, {"now", base::Json((*f1)->renderTick / 30.0)}, {"hud", base::Json(ui->hud)}});
  const view::Frame& sf = seam.fill(raw, match, tRender);
  test::equal(static_cast<double>(sf.hud.numbers.size()), 11.0, "11 distinct floats emitted (no duplicates, no programCost)");

  auto findText = [&](const std::string& text) -> const view::CombatNumber* {
    for (const view::CombatNumber& n : sf.hud.numbers)
      if (std::string(n.text) == text) return &n;
    return nullptr;
  };
  const auto* onDrone = findText("+20 CR");
  const auto* fogDrone = findText("+24 CR");
  const auto* unpaid = findText("Last hit");
  const auto* denied = findText("denied");
  const auto* seenCamp = findText("+60 CR");
  const auto* fogCamp = findText("+70 CR");
  const auto* kill = findText("+300 CR");
  const auto* assist = findText("+150 CR");
  const auto* structure = findText("+250 CR");
  const auto* wrecker = findText("+400 CR");
  const auto* share = findText("+10 CR");
  test::ok(onDrone && fogDrone && unpaid && denied && seenCamp && fogCamp && kill && assist && structure && wrecker && share,
           "all 11 credit float variants emitted");
  test::ok(onDrone->kind == view::NumberKind::Credits && onDrone->pos.x == 120.f && onDrone->pos.y == 125.f &&
           std::fabs(onDrone->height - 1.35f) < 0.01f);
  test::ok(fogDrone->kind == view::NumberKind::Credits && fogDrone->pos.x < -10000.f && fogDrone->pos.y < -10000.f);
  test::ok(unpaid->kind == view::NumberKind::LastHit && std::fabs(unpaid->until - unpaid->since - 1.1) < 0.01);
  test::ok(denied->kind == view::NumberKind::Denied && std::fabs(denied->height - 1.6f) < 0.01f &&
           std::fabs(denied->until - denied->since - 0.9) < 0.01);
  test::ok(seenCamp->pos.x == 80.f && seenCamp->pos.y == 40.f && std::fabs(seenCamp->height - 1.35f) < 0.01f);
  test::ok(std::fabs(fogCamp->height - 1.6f) < 0.01f);
  test::ok(kill->pos.x == 122.f && kill->pos.y == 124.f && std::fabs(kill->height - 3.05f) < 0.01f);
  test::ok(assist->pos.x == 122.f && assist->pos.y == 124.f && std::fabs(assist->height - 3.05f) < 0.01f);
  test::ok(std::fabs(static_cast<double>(structure->pos.x) - enemyStruct->x) < 0.01 &&
           std::fabs(static_cast<double>(structure->pos.y) - enemyStruct->y) < 0.01 && std::fabs(structure->height - 1.6f) < 0.01f);
  test::ok(std::fabs(static_cast<double>(wrecker->pos.x) - wreckerObj->x) < 0.01 &&
           std::fabs(static_cast<double>(wrecker->pos.y) - wreckerObj->y) < 0.01 && std::fabs(wrecker->height - 3.8f) < 0.01f);
  test::ok(std::fabs(share->height - 1.6f) < 0.01f);
  test::ok(std::fabs(sf.now - onDrone->since) < 0.01, "born mapped onto Frame::now despite +40 s client clock offset");
}

}  // namespace cl::client
