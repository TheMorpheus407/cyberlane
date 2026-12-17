// The client's Program side without a browser: quick-cast aiming (what the preview shows, what a release sends,
// why it would be refused), the shapes derived from every catalogue Program, and the fog field against the core's
// own vision at every cell centre.
#include <cmath>
#include "base/test.h"
#include "bots/builds.h"
#include "client/frame/frame.h"
#include "client/game/castAim.h"
#include "client/game/fog.h"
#include "client/game/nav.h"
#include "client/match/match.h"
#include "client/programs/model.h"
#include "client/seam/seamFrame.h"
#include "league/content.h"
#include "protocol/messages.h"
#include "sim/context.h"
#include "sim/programs/types.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/systems/vision.h"
#include "sim/types.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"
#include "sim/world/world.h"

namespace cl::client {

static base::Ref<ProgramInfo> program(std::string id);
static base::Ref<AimInput> input(base::Ref<ProgramInfo> info, base::Fn<void(base::Ref<AimInput>)> o = [](base::Ref<AimInput>) {});

static base::Ref<league::MatchContent> content() {
  static thread_local const auto value = league::loadContent("district", "4v4");
  return value;
}

static base::Ref<ProgramBook> book() {
  static thread_local const auto value = base::create<ProgramBook>(content()->balance);
  return value;
}

static base::Ref<ProgramInfo> program(std::string id) {
  for (const auto& b : bots::BUILDS().values()) {
    for (const auto& s : b->opening) {
      if (s.is<bots::StepProgram>() || s.is<bots::StepReplace>()) {
        const auto def = s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program;
        if (def->id == id) return *book()->info(base::toJson(def));
      }
    }
  }
  throw base::Error(base::cat("no ", id));
}

static base::Ref<AimInput> input(base::Ref<ProgramInfo> info, base::Fn<void(base::Ref<AimInput>)> o) {
  const auto i = base::make<AimInput>({
      .info = info,
      .sx = 50,
      .sy = 50,
      .selfId = 1,
      .selfRadius = 0.5,
      .myTeam = "A",
      .cx = 60,
      .cy = 50,
      .hovered = base::none,
      .charges = 1,
      .bandwidth = 300,
      .energy = 100,
      .integrity = 600,
      .credits = 500,
      .disabled = false,
      .rooted = false,
      .busy = false,
  });
  o(i);
  return i;
}

CL_TEST("casting: a Program that costs Credits per use is locked without them, like the core refuses it") {
  const auto toll = *book()->info(base::JsonObject{
      {"id", "toll"},
      {"root", base::JsonObject{{"block", "act.active"},
                                {"charges", base::JsonObject{{"block", "act.charges"},
                                                             {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 6}}}}}},
                                {"cost", base::JsonObject{{"block", "res.cost"}, {"credits", 30}}},
                                {"do", base::JsonArray{base::JsonObject{
                                           {"block", "del.target_enemy"},
                                           {"range", 7},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}}}}}}}}}});
  test::equal(toll->cost->credits, 30);
  test::equal(readiness(input(toll, [](base::Ref<AimInput> i) { i->credits = 29; })), "noCredits");
  test::equal(readiness(input(toll, [](base::Ref<AimInput> i) { i->credits = 30; })), base::none);
}

CL_TEST("casting: every catalogue Program compiles in the client and has a shape to aim with") {
  const base::Array<base::Ref<sim::ProgramDef>> defs = {bots::UPLINK()};
  for (const auto& b : bots::BUILDS().values()) {
    for (const auto& s : b->opening) {
      if (s.is<bots::StepProgram>()) defs.push(s.as<bots::StepProgram>()->program);
      if (s.is<bots::StepReplace>()) defs.push(s.as<bots::StepReplace>()->program);
    }
  }
  for (const auto& def : defs) {
    const auto info = book()->info(base::toJson(def));
    test::ok(info, base::cat(def->id, " compiles"));
    const auto r = aimCast(input(*info));
    test::ok(r->shapes.length() > 0, base::cat(def->id, " shows a preview"));
  }
  const auto uplink = book()->info(base::toJson(bots::UPLINK()));
  test::equal(uplink ? base::Opt<bool>(uplink->recall) : base::none, true, "the Uplink is recognised for the B key");
  test::equal(program("needle")->recall, false);
}

CL_TEST("casting: a skillshot aims from the caster towards the cursor and sends the cursor as its point") {
  const auto r = aimCast(input(program("needle"), [](base::Ref<AimInput> i) {
    i->cx = 50;
    i->cy = 60;
  }));
  test::equal(r->reason, base::none);
  const auto line = r->shapes.find([](base::Ref<AimResultShapes> s) { return s->main; });
  test::ok(line && line->shape.is<HoloShapeLine>());
  test::equal(line->shape.as<HoloShapeLine>()->length, 13);
  test::ok(base::abs(line->shape.as<HoloShapeLine>()->dx) < 1e-9 && base::abs(line->shape.as<HoloShapeLine>()->dy - 1) < 1e-9, "towards the cursor");
  test::deepEqual(r->cmd, base::make<sim::CommandCast>({.type = sim::CommandTag::cast, .program = "needle", .x = 50, .y = 60}));
}

CL_TEST("casting: a ground circle is pulled in to its cast range, like the core does") {
  const auto r = aimCast(input(program("mire"), [](base::Ref<AimInput> i) {
    i->cx = 80;
    i->cy = 50;
  }));
  const auto circle = r->shapes.find([](base::Ref<AimResultShapes> s) { return s->main; });
  test::ok(circle && circle->shape.is<HoloShapeCircle>());
  const double x = circle->shape.as<HoloShapeCircle>()->x;
  test::ok(base::abs(x - 61) < 1e-9, base::cat("centre at the 11 m cast range (", x, ")"));
  test::ok(r->shapes.some([](base::Ref<AimResultShapes> s) { return s->shape.is<HoloShapeRange>(); }), "with the range ring");
}

CL_TEST("casting: a targeted Program takes the enemy under the cursor, refuses nothing, an ally, or out of range") {
  const auto lock = program("lock");
  test::equal(aimCast(input(lock))->reason, "needsTarget");
  const auto enemy = base::make<AimUnit>({.id = 9, .x = 56, .y = 50, .radius = 0.5, .team = "B", .kind = "operative"});
  const auto ok = aimCast(input(lock, [&](base::Ref<AimInput> i) { i->hovered = enemy; }));
  test::equal(ok->reason, base::none);
  test::equal(ok->cmd ? ok->cmd->target : base::none, 9);
  test::equal(aimCast(input(lock,
                            [&](base::Ref<AimInput> i) {
                              i->hovered = base::make<AimUnit>(*enemy);
                              i->hovered->x = 59;
                            }))
                  ->reason,
              "outOfRange", "8 m range, centre to edge");
  test::equal(aimCast(input(lock,
                            [&](base::Ref<AimInput> i) {
                              i->hovered = base::make<AimUnit>(*enemy);
                              i->hovered->team = "A";
                            }))
                  ->reason,
              "needsTarget", "an ally is no target for it");
  test::equal(aimCast(input(lock,
                            [&](base::Ref<AimInput> i) {
                              i->hovered = base::make<AimUnit>(*enemy);
                              i->hovered->kind = "drone";
                            }))
                  ->reason,
              "needsTarget", "Lock takes Operatives only");
}

CL_TEST("casting: readiness mirrors the core's checks the client can know") {
  const auto needle = program("needle");
  test::equal(readiness(input(needle, [](base::Ref<AimInput> i) { i->charges = 0; })), "noCharge");
  test::equal(readiness(input(needle, [](base::Ref<AimInput> i) { i->bandwidth = 10; })), "noBandwidth");
  test::equal(readiness(input(needle, [](base::Ref<AimInput> i) { i->disabled = true; })), "disabled");
  test::equal(readiness(input(needle, [](base::Ref<AimInput> i) { i->busy = true; })), "busy");
  test::equal(readiness(input(program("slip"), [](base::Ref<AimInput> i) { i->rooted = true; })), "rooted", "a dash cannot be cast while rooted");
  test::equal(readiness(input(program("sting"))), "passive");
  test::equal(aimCast(input(needle, [](base::Ref<AimInput> i) { i->charges = 0; }))->cmd, base::none, "nothing is sent that the core would refuse");
}

CL_TEST("casting: the fog field drawn from the view equals the core's vision at every cell centre") {
  const auto ctx = sim::createContext(content()->map, content()->balance, content()->mode, content()->pricing);
  const auto world = sim::createWorld(ctx, 3);
  for (double i = 0; i < 30 * 45; i++) sim::step(ctx, world);
  const auto nav = base::create<Nav>(ctx->map, ctx->balance, sim::TeamName::A);
  for (const auto& seat : base::Array<double>{0, 4}) {
    const auto view = sim::buildPlayerView(ctx, world, seat);
    const auto team = world->players[seat]->team;
    const auto fog = base::create<FogField>(nav, ctx->map->width, ctx->map->height);
    fog->compute(view);
    fog->ease(0, true);
    const auto self = *sim::getEntity(world, world->players[seat]->entityId);
    double cells = 0;
    double seen = 0;
    for (double j = 0; j < fog->rows; j++) {
      for (double i = 0; i < fog->cols; i++) {
        const double x = i + 0.5;
        const double y = j + 0.5;
        if (!nav->isOpen(x, y)) continue;
        // A probe unit at the cell centre: what the core would say about a body standing there.
        const auto probe = base::make<sim::Entity>(*self);
        probe->x = x;
        probe->y = y;
        probe->kind = sim::EntityKind::operative;
        probe->team = 1 - team;
        probe->coverId = sim::coverAt(ctx->grid, x, y);
        const bool core = sim::teamSees(ctx, world, team, probe, 14);
        const bool client = fog->value[j * fog->cols + i] == 1;
        test::equal(client, core, base::cat("seat ", seat, ": cell (", x, ", ", y, ")"));
        cells++;
        if (core) seen++;
      }
    }
    test::ok(cells > 5000 && seen > 500, base::cat(cells, " open cells checked, ", seen, " seen"));
  }
}

namespace {
class StubMatchLink : public MatchLink {
 public:
  double next = 1;
  base::Array<sim::Command> sent = {};
  double command(sim::Command cmd) override {
    sent.push(cmd);
    return next++;
  }
  double reserve() override { return next++; }
  void commandAs(double, sim::Command cmd) override { sent.push(cmd); }
};
}  // namespace

CL_TEST("casting: frame emits ProgramLook, valid/invalid aim shapes in radians, castAt on display clock and CastStart radii") {
  const auto c = league::loadContent("backstreet", "2v2");
  const auto ctx = sim::createContext(c->map, c->balance, c->mode, c->pricing);
  const auto world = sim::createWorld(ctx, 7);
  // Equip one Program of each shape on seat 0: Line, Cone, Circle, Nova, Dash, Blink, Target, Self.
  const base::Array<base::Ref<sim::ProgramDef>> kit = {
      base::castJson<base::Ref<sim::ProgramDef>>(base::JsonObject{
          {"id", "needle"},
          {"name", "Needle"},
          {"root",
           base::JsonObject{{"block", "act.active"},
                            {"castTime", 0.15},
                            {"charges", base::JsonObject{{"block", "act.charges"},
                                                         {"max", 1},
                                                         {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}},
                            {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 15}}},
                            {"do", base::JsonArray{base::JsonObject{
                                       {"block", "del.line"},
                                       {"range", 8},
                                       {"width", 0.6},
                                       {"speed", 24},
                                       {"onHit", base::JsonArray{base::JsonObject{
                                                     {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 20}}}, {"type", "tech"}}}}}}}}}}),
      base::castJson<base::Ref<sim::ProgramDef>>(base::JsonObject{
          {"id", "sweep"},
          {"name", "Sweep"},
          {"root",
           base::JsonObject{
               {"block", "act.active"},
               {"castTime", 0.15},
               {"charges", base::JsonObject{{"block", "act.charges"},
                                            {"max", 1},
                                            {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}},
               {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 15}}},
               {"do", base::JsonArray{base::JsonObject{
                          {"block", "del.cone"},
                          {"range", 5},
                          {"angle", 60},
                          {"effects", base::JsonArray{base::JsonObject{
                                          {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 20}}}, {"type", "tech"}}}}}}}}}}),
      base::castJson<base::Ref<sim::ProgramDef>>(base::JsonObject{
          {"id", "ripple"},
          {"name", "Ripple"},
          {"root",
           base::JsonObject{
               {"block", "act.active"},
               {"castTime", 0.15},
               {"charges", base::JsonObject{{"block", "act.charges"},
                                            {"max", 1},
                                            {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}},
               {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 15}}},
               {"do", base::JsonArray{base::JsonObject{
                          {"block", "del.circle"},
                          {"range", 5},
                          {"radius", 1.5},
                          {"effects", base::JsonArray{base::JsonObject{
                                          {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 20}}}, {"type", "tech"}}}}}}}}}}),
      base::castJson<base::Ref<sim::ProgramDef>>(base::JsonObject{
          {"id", "pulse"},
          {"name", "Pulse"},
          {"root",
           base::JsonObject{
               {"block", "act.active"},
               {"castTime", 0.15},
               {"charges", base::JsonObject{{"block", "act.charges"},
                                            {"max", 1},
                                            {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}},
               {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 15}}},
               {"do", base::JsonArray{base::JsonObject{
                          {"block", "del.nova"},
                          {"radius", 3},
                          {"effects", base::JsonArray{base::JsonObject{
                                          {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 25}}}, {"type", "tech"}}}}}}}}}}),
      base::castJson<base::Ref<sim::ProgramDef>>(base::JsonObject{
          {"id", "stride"},
          {"name", "Stride"},
          {"root",
           base::JsonObject{{"block", "act.active"},
                            {"castTime", 0.15},
                            {"charges", base::JsonObject{{"block", "act.charges"},
                                                         {"max", 1},
                                                         {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}},
                            {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 15}}},
                            {"do", base::JsonArray{base::JsonObject{{"block", "mob.dash"}, {"distance", 3}}}}}}}),
      base::castJson<base::Ref<sim::ProgramDef>>(base::JsonObject{
          {"id", "blink"},
          {"name", "Blink"},
          {"root",
           base::JsonObject{{"block", "act.active"},
                            {"castTime", 0.15},
                            {"charges", base::JsonObject{{"block", "act.charges"},
                                                         {"max", 1},
                                                         {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}},
                            {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 15}}},
                            {"do", base::JsonArray{base::JsonObject{{"block", "mob.blink"}, {"distance", 4}}}}}}}),
      base::castJson<base::Ref<sim::ProgramDef>>(base::JsonObject{
          {"id", "contact"},
          {"name", "Contact"},
          {"root",
           base::JsonObject{
               {"block", "act.active"},
               {"castTime", 0.15},
               {"charges", base::JsonObject{{"block", "act.charges"},
                                            {"max", 1},
                                            {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}},
               {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 15}}},
               {"do", base::JsonArray{base::JsonObject{
                          {"block", "del.target_enemy"},
                          {"range", 5},
                          {"effects", base::JsonArray{base::JsonObject{
                                          {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 20}}}, {"type", "kinetic"}}}}}}}}}}),
      base::castJson<base::Ref<sim::ProgramDef>>(base::JsonObject{
          {"id", "buffer"},
          {"name", "Buffer"},
          {"root",
           base::JsonObject{
               {"block", "act.active"},
               {"castTime", 0.15},
               {"charges", base::JsonObject{{"block", "act.charges"},
                                            {"max", 1},
                                            {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}},
               {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 15}}},
               {"do", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", base::JsonObject{{"flat", 20}}}, {"seconds", 2}}}}}}}),
  };
  world->players[0]->credits = 10000;
  const auto buy =
      sim::commitBuild(ctx, world, 0, base::Json(base::JsonObject{{"augments", base::Json(base::JsonObject{})}, {"programs", base::toJson(kit)}}));
  test::ok(buy->ok, "kit installed in sim world");
  // Step past the 10 s recharge time so every Program holds a ready charge.
  for (int i = 0; i < 360; i++) sim::step(ctx, world);

  const auto start = base::make<protocol::MatchStart>(
      {.modeId = "2v2",
       .mapId = "backstreet",
       .seat = 0,
       .team = sim::TeamName::A,
       .tickRate = 30,
       .windowTicks = 3,
       .map = c->map,
       .balance = c->balance,
       .mode = c->mode,
       .roster =
           {
               base::make<protocol::RosterEntry>({0, sim::TeamName::A, "Me", base::none, protocol::FigureId::sudo}),
               base::make<protocol::RosterEntry>({1, sim::TeamName::A, "Ally", std::string("tank"), protocol::FigureId::lux}),
               base::make<protocol::RosterEntry>({2, sim::TeamName::B, "Foe1", std::string("poke"), protocol::FigureId::oma}),
               base::make<protocol::RosterEntry>({3, sim::TeamName::B, "Foe2", base::none, protocol::FigureId::volty}),
           },
       .pricing = c->pricing,
       .automation = protocol::AutomationLevelName::full});
  const auto link = base::create<StubMatchLink>();
  const auto m = base::create<Match>(start, link, base::make<MatchSettings>({.attackMoveClick = true, .lastHitMarker = true}));
  const auto builder = base::create<FrameBuilder>(start);
  SeamFrame seam;
  // Simulate session clock far ahead of match clock (e.g. 500 s after boot) to test castAt clock conversion.
  double wallMs = 500000.0;
  m->startClock(wallMs - 1000.0, true);
  const auto view = sim::buildPlayerView(ctx, world, 0);
  const auto wired = protocol::wireView(view);
  protocol::ViewEncoder enc;
  m->onMessage(protocol::ServerMessage(enc.message(wired->snapshot, wired->events)), wallMs);
  const auto stepSeam = [&]() -> const view::Frame& {
    wallMs += 33.0;
    const auto fr = m->step(wallMs, 33.0);
    test::ok(fr, "match stepped");
    // The seam with the client's clock, as SeamClient fills it: castAt is put on Frame::now there.
    return seam.fill(base::Json(builder->build(m, *fr, 0.033, 10, true)), base::none, wallMs);
  };
  const auto& f0 = stepSeam();
  test::ok(f0.programs.size() >= 8, "Frame::programs populated for equipped kit");
  // Every slot of the kit holds its charge: none names a next one. The Uplink, still charging from the start, does.
  for (const auto& s : f0.self.programs) {
    if (s.uplink)
      test::ok(s.charges == s.maxCharges ? s.chargeReadyAt == 0.0 : s.chargeReadyAt > f0.now,
               base::cat("the Uplink's next charge ", s.chargeReadyAt));
    else
      test::ok(s.id.empty() || s.chargeReadyAt == 0.0, base::cat("a full slot has no next charge (slot ", s.slot, ": ", s.chargeReadyAt, ")"));
  }
  const auto findLook = [&](const char* id) -> const view::ProgramLook* {
    for (const auto& p : f0.programs)
      if (p.id == id && p.owner == 0) return &p;
    return nullptr;
  };
  const auto nearF = [](float a, double b, double eps = 1e-3) {
    return std::fabs(static_cast<double>(a) - b) < eps;
  };
  const auto* needleLook = findLook("needle");
  const auto* sweepLook = findLook("sweep");
  const auto* rippleLook = findLook("ripple");
  const auto* pulseLook = findLook("pulse");
  const auto* strideLook = findLook("stride");
  const auto* blinkLook = findLook("blink");
  const auto* bufferLook = findLook("buffer");
  test::ok(needleLook && nearF(needleLook->length, 8.0) && nearF(needleLook->width, 0.6) && !needleLook->harmless, "needle ProgramLook");
  test::ok(sweepLook && nearF(sweepLook->range, 5.0) && nearF(sweepLook->angle, 60.0 * 3.14159265358979323846 / 180.0),
           "sweep ProgramLook angle in radians");
  test::ok(rippleLook && nearF(rippleLook->range, 5.0) && nearF(rippleLook->radius, 1.5), "ripple ProgramLook");
  test::ok(pulseLook && nearF(pulseLook->radius, 3.0) && pulseLook->ultimate, "pulse ProgramLook radius and ultimate");
  test::ok(strideLook && nearF(strideLook->range, 3.0) && !strideLook->blink && strideLook->harmless, "stride dash ProgramLook");
  test::ok(blinkLook && nearF(blinkLook->range, 4.0) && blinkLook->blink && blinkLook->harmless, "blink ProgramLook");
  test::ok(bufferLook && bufferLook->hasShield && bufferLook->harmless, "buffer shield ProgramLook");

  // Aim pointer 6 m east of self.
  const double px = view->self->x + 6.0;
  const double py = view->self->y + 1.0;
  m->setPointer(px, py, base::none, true);

  // Aim Line (slot 0), Cone (slot 1), Circle (slot 2), Nova (slot 3), Dash (slot 4), Blink (slot 5), Target (slot 6, invalid!), Self (slot 7).
  m->programDown(0, "Q", "P", wallMs);
  const auto& fLine = stepSeam();
  test::equal(fLine.self.aim.shown, true, "Line aim shown");
  test::equal(static_cast<int>(fLine.self.aim.shape), static_cast<int>(view::AimShape::Line), "Line aim shape");
  test::ok(nearF(fLine.self.aim.range, 8.0), base::cat("Line aim range got ", static_cast<double>(fLine.self.aim.range)));
  test::ok(nearF(fLine.self.aim.width, 0.6), base::cat("Line aim width got ", static_cast<double>(fLine.self.aim.width)));
  test::equal(fLine.self.aim.valid, true, "Line aim valid");

  m->programDown(1, "W", "P", wallMs);
  const auto& fCone = stepSeam();
  test::ok(fCone.self.aim.shown && fCone.self.aim.shape == view::AimShape::Cone && nearF(fCone.self.aim.range, 5.0) &&
               nearF(fCone.self.aim.angle, 60.0 * 3.14159265358979323846 / 180.0),
           "Cone aim range & angle in radians");

  m->programDown(2, "E", "P", wallMs);
  const auto& fCircle = stepSeam();
  test::ok(fCircle.self.aim.shown && fCircle.self.aim.shape == view::AimShape::Circle && nearF(fCircle.self.aim.range, 5.0) &&
               nearF(fCircle.self.aim.radius, 1.5),
           "Circle aim range & radius");

  m->programDown(4, "1", "P", wallMs);
  const auto& fDash = stepSeam();
  test::ok(fDash.self.aim.shown && fDash.self.aim.shape == view::AimShape::Move && nearF(fDash.self.aim.range, 3.0), "Dash aim distance");

  // Invalid target aim (no enemy under pointer): must stay Target shape AND keep pointer coordinates instead of collapsing to self!
  m->programDown(6, "3", "P", wallMs);
  const auto& fTarget = stepSeam();
  test::ok(fTarget.self.aim.shown && fTarget.self.aim.shape == view::AimShape::Target && !fTarget.self.aim.valid &&
               nearF(fTarget.self.aim.range, 5.0) && nearF(fTarget.self.aim.to.x, px, 0.1),
           "Invalid Target aim keeps range and pointer position");

  // Release Dash (slot 4) -> CastStart carries dashLength and slot castAt matches Frame.now clock!
  m->programDown(4, "1", "P", wallMs);
  stepSeam();
  m->programUp(4, wallMs);
  const auto& fCast = stepSeam();
  bool sawDashCast = false;
  for (const auto& ev : fCast.events) {
    if (const auto* cs = std::get_if<view::CastStart>(&ev.beat)) {
      if (cs->program == "stride" && cs->predicted && cs->dashLength >= 2.9f) sawDashCast = true;
    }
  }
  test::ok(sawDashCast, "Predicted dash CastStart carries dashLength");
  const view::ProgramSlot* slot4 = nullptr;
  for (const auto& s : fCast.self.programs)
    if (s.slot == 4) slot4 = &s;
  test::ok(slot4 && slot4->castAt > 0 && fCast.now >= slot4->castAt && (fCast.now - slot4->castAt) < 0.26,
           "ProgramSlot::castAt is on Frame.now clock so the 260 ms flash fires");
  // The dash just cast has its next charge in its 10 s, counted from the view's tick (a little ahead of the drawn
  // clock) on Frame::now's clock.
  test::ok(slot4 && slot4->chargeReadyAt - fCast.now > 9.5 && slot4->chargeReadyAt - fCast.now < 10.6,
           base::cat("the dash's next charge in its 10 s (", slot4 ? slot4->chargeReadyAt - fCast.now : -1.0, " s)"));
}

}  // namespace cl::client
