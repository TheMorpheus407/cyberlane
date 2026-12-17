#include "base/test.h"
#include "client/frame/interface.h"
#include "client/frame/orders.h"
#include "league/content.h"
#include "protocol/snapshot.h"
#include "sim/view/view.h"
#include "tests/client/deskFixture.h"
#include "tests/sim/helpers.h"

namespace cl::client {
namespace {

struct Link : MatchLink {
  double seq = 0;
  double command(sim::Command) override { return ++seq; }
  double reserve() override { return ++seq; }
  void commandAs(double, sim::Command) override {}
};

using Structure = base::Ref<sim::StructureView>;
using Output = base::Ref<InterfaceFrameResult>;

struct MatchRun {
  base::Ref<Interface> ui;
  base::Ref<MatchFrame> frame;

  explicit MatchRun(bool engine = true) {
    const auto content = league::loadContent("backstreet", "1v1");
    const auto scene = sim::scene(base::make<sim::SceneOptions>({.map = content->map, .teamSize = 1}));
    const auto view = sim::buildPlayerView(scene->ctx, scene->world, 0);
    const auto start = base::make<protocol::MatchStart>({
        .modeId = "1v1",
        .mapId = content->map->id,
        .seat = 0,
        .team = view->team,
        .tickRate = 30,
        .windowTicks = 3,
        .map = content->map,
        .balance = content->balance,
        .mode = content->mode,
        .roster = {base::make<protocol::RosterEntry>({0, sim::TeamName::A, "Player", base::none, protocol::FigureId::hush}),
                   base::make<protocol::RosterEntry>({1, sim::TeamName::B, "Rival", base::none, protocol::FigureId::lux})},
        .pricing = content->pricing,
        .automation = protocol::AutomationLevelName::full,
    });
    const auto match = base::create<Match>(start, base::create<Link>(), base::make<MatchSettings>({.attackMoveClick = false, .lastHitMarker = true}));
    const auto orders = base::create<BuildOrders>(base::create<DeskStore>(), std::string("hush"));
    ui = base::create<Interface>(start, match, orders, DEFAULT_AUDIO_SETTINGS());
    ui->audio->everyEvent = engine;
    match->startClock(0, true);
    match->live = true;
    const auto wire = protocol::wireView(view);
    match->onMessage(base::create<protocol::ViewEncoder>()->message(wire->snapshot, wire->events), 0);
    frame = *match->step(0, 16);
  }

  Structure structure(std::string kind, sim::TeamName team = sim::TeamName::A) const {
    return *frame->view->structures.find([&](Structure s) { return s->team == team && s->kind == kind; });
  }

  void focus(double x, double y, double width = 1) {
    ui->intent({{"type", "CameraFocus"}, {"focus", Json{{"x", x}, {"y", y}}}, {"zoom", 1}, {"width", width}}, 0);
  }

  Output hit(double now, base::Array<Structure> targets) {
    frame->beats = {};
    for (const auto& target : targets) {
      const auto damage = base::make<sim::ViewEventDamage>({.tick = 0,
                                                            .target = target->id,
                                                            .attacker = base::none,
                                                            .amount = 5,
                                                            .damageType = sim::DamageType::kinetic,
                                                            .sourceKind = sim::SourceKind::basicAttack});
      frame->beats.push(base::make<MatchBeatEvent>({.at = now, .ev = damage, .predicted = false, .shown = 0}));
    }
    const auto out = ui->frame(frame, now);
    frame->arrived = {};
    frame->observed = {};
    return out;
  }
};

double alarms(Output out) {
  return out->audio["sounds"]
      .asArray()
      .filter([](base::Json sound) { return sound["id"] == "core_alarm" && !sound["positional"].asBool(); })
      .length();
}

void quiet(Output out) {
  test::equal(alarms(out), 0);
  test::equal(out->audio["edgeCues"].asArray().length(), 0);
  test::ok(out->hud["banner"].isNullish());
  test::equal(out->hud["minimap"]["activePings"].asArray().length(), 0);
}

void warning(Output out, Structure target, double now) {
  test::equal(alarms(out), 1);
  const auto cues = out->audio["edgeCues"].asArray();
  test::equal(cues.length(), 1);
  test::ok(cues[0]["label"] == (target->kind == "gate" ? "GATE UNDER FIRE" : "NODE UNDER FIRE"));
  test::ok(cues[0]["side"] == "right");
  const auto banner = out->hud["banner"];
  test::ok(banner["text"].asString().find(*target->lane) != std::string::npos);
  test::ok(banner["since"] == now);
  const auto pings = out->hud["minimap"]["activePings"].asArray();
  test::equal(pings.length(), 1);
  test::ok(pings[0]["x"] == target->x && pings[0]["y"] == target->y && pings[0]["at"] == now);
}

CL_TEST("distant damage warns once per structure for 20 seconds from the first hit") {
  MatchRun run;
  const auto node = run.structure("outer");
  run.focus(node->x - 40, node->y);
  warning(run.hit(0, {node, node}), node, 0);
  const auto burst = run.hit(200, {node});
  test::equal(alarms(burst), 0);
  test::ok(burst->hud["banner"]["since"] == 0);
  test::equal(burst->hud["minimap"]["activePings"].asArray().length(), 1);
  quiet(run.hit(3000, {node}));
  quiet(run.hit(19999, {node}));
  warning(run.hit(20000, {node}), node, 20000);
}

CL_TEST("the first frame listens at the Operative and camera changes apply to the current hit") {
  MatchRun run;
  const auto gate = run.structure("gate");
  run.frame->self->x = gate->x;
  run.frame->self->y = gate->y;
  quiet(run.hit(0, {gate}));
  run.focus(gate->x - 30, gate->y, 2);
  quiet(run.hit(200, {gate}));
  run.focus(gate->x - 30, gate->y);
  warning(run.hit(216, {gate}), gate, 216);
}

CL_TEST("simultaneous distant hits on different Nodes have independent alarms and pings") {
  MatchRun run;
  const auto outer = run.structure("outer");
  const auto middle = run.structure("middle");
  run.focus(outer->x + 40, outer->y);
  const auto out = run.hit(0, {outer, middle, middle});
  test::equal(alarms(out), 2);
  test::equal(out->hud["minimap"]["activePings"].asArray().length(), 2);
  test::ok(out->hud["banner"]["text"].asString().find("Outer Node") != std::string::npos);
  const auto next = run.hit(3000, {});
  test::ok(next->hud["banner"]["text"].asString().find("Middle Node") != std::string::npos);
  quiet(run.hit(6000, {outer, middle}));
}

CL_TEST("only distance gains below a quarter trigger a warning") {
  MatchRun run;
  const auto node = run.structure("middle");
  run.focus(node->x - 23, node->y);
  quiet(run.hit(0, {node}));
  run.focus(node->x - 24, node->y);
  warning(run.hit(16, {node}), node, 16);
}

CL_TEST("rival structures and the tape path never raise distant warnings") {
  for (const bool engine : {true, false}) {
    MatchRun run(engine);
    run.focus(0, 0);
    const auto team = engine ? sim::TeamName::B : sim::TeamName::A;
    quiet(run.hit(0, {run.structure("outer", team), run.structure("middle", team), run.structure("gate", team)}));
  }
}

}  // namespace
}  // namespace cl::client
