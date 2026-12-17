// What a script draws for its own player: checked and capped by the host, handed to the embedder next to the
// commands, and never part of them. Nothing of it reaches the rules core, so the match and its hash are the same
// with drawings and without.
#include "script/draw.h"
#include "base/test.h"
#include "sim/systems/hashState.h"
#include "sim/systems/transaction.h"
#include "tests/script/helpers.h"
#include "tests/sim/helpers.h"

namespace cl::script {

static base::Ref<sim::Scene> duel();

static base::Ref<sim::Scene> duel() {
  const auto s = sim::scene();
  sim::place(s, sim::operative(s, 0), 36, 20);
  sim::place(s, sim::operative(s, 2), 40, 20);
  sim::place(s, sim::operative(s, 1), 12, 20);
  sim::place(s, sim::operative(s, 3), 68, 20);
  sim::run(s, 3);
  return s;
}

CL_TEST("draw: shapes, anchors, colours and lifetimes are read as given, within their limits") {
  const auto result = readDraws(
      base::JsonArray{
          base::JsonObject{{"kind", "text"},
                           {"text", "ENGAGE\nnow" + base::repeat("!", 50)},
                           {"at", base::JsonObject{{"screen", "top"}}},
                           {"color", "red"},
                           {"seconds", 2},
                           {"key", "mode"}},
          base::JsonObject{{"kind", "ring"}, {"at", base::JsonObject{{"unit", 7}}}, {"radius", 99}, {"color", "#A0B0C0"}},
          base::JsonObject{{"kind", "line"},
                           {"at", base::JsonObject{{"x", 1}, {"y", 2}}},
                           {"to", base::JsonObject{{"unit", 9}}},
                           {"color", "pink"},
                           {"seconds", 60}},
          base::JsonObject{{"kind", "marker"}, {"at", base::JsonObject{{"unit", 9}}}, {"seconds", 0}},
          base::JsonObject{{"kind", "clear"}, {"key", "mode"}},
      },
      300, 30);
  const auto ops = result->ops;
  const double malformed = result->malformed;
  const double tooMany = result->tooMany;
  test::equal(malformed + tooMany, 0);
  const auto text = ops[0].as<Drawing>();
  const auto ring = ops[1].as<Drawing>();
  const auto line = ops[2].as<Drawing>();
  const auto marker = ops[3].as<Drawing>();
  const auto clear = ops[4];
  test::equal(*text->text, "ENGAGE now" + base::repeat("!", 30), "40 characters, a line break becomes a space");
  test::deepEqual(base::JsonArray{base::toJson(text->at), text->color, text->until, base::toJson(text->key)},
                  base::JsonArray{base::JsonObject{{"screen", "top"}}, DRAW_COLORS()["red"], 360, "mode"});
  test::deepEqual(base::JsonArray{base::toJson(ring->at), base::toJson(ring->radius), ring->color, ring->until},
                  base::JsonArray{base::JsonObject{{"unit", 7}}, DRAW_LIMITS()->radius, "#a0b0c0", 315});
  test::deepEqual(base::JsonArray{base::toJson(line->at), base::toJson(line->to), line->color, line->until},
                  base::JsonArray{base::JsonObject{{"x", 1}, {"y", 2}}, base::JsonObject{{"unit", 9}}, DRAW_COLORS()["white"],
                                  300 + DRAW_LIMITS()->seconds * 30});
  test::equal(marker->until, 303, "a tenth of a second at least");
  test::deepEqual(clear, base::JsonObject{{"kind", "clear"}, {"key", "mode"}});
}

CL_TEST("draw: malformed drawings are refused, and a window passes at most twelve new ones") {
  const auto bad = readDraws(base::Json::parse(R"([
    {"kind":"ring","at":{"x":1,"y":2},"radius":-1},
    {"kind":"marker","at":{"x":1,"y":2}},
    {"kind":"ring","at":{"screen":"top"},"radius":3},
    {"kind":"text","at":{"screen":"left"},"text":"x"},
    {"kind":"blink","at":{"unit":1}},
    "ring"
  ])"),
                             0, 30);
  test::deepEqual(base::Array<double>{bad->ops.length(), bad->malformed}, base::Array<double>{0, 6});
  const base::JsonArray raw;
  for (double i = 0; i < 20; i++) {
    raw.push(base::JsonObject{{"kind", "ring"}, {"at", base::JsonObject{{"unit", 1}}}, {"radius", 2}});
  }
  raw.push(base::JsonObject{{"kind", "clear"}, {"key", nullptr}});
  const auto many = readDraws(raw, 0, 30);
  test::deepEqual(base::Array<double>{many->ops.length(), many->tooMany},
                  base::Array<double>{DRAW_LIMITS()->perWindow + 1, 20 - DRAW_LIMITS()->perWindow});
  const auto last = many->ops.at(-1);
  test::equal(last.has() ? base::toJson(*last)["kind"] : base::Json{}, base::Json("clear"), "a clear always passes");
}

static const std::string DRAWS = R"lua(local cl = require("cyberlane")
function on_window(view)
  local me = view.self
  local foe = cl.enemies("operative")[1]
  cl.draw_ring(me, me.attackRange, { key = "range", color = "cyan" })
  cl.draw_marker(foe, { key = "target", color = "red" })
  cl.draw_line(me, foe)
  cl.draw_text("ENGAGE", "top", { key = "mode", seconds = 1 })
  cl.draw_text("mine", { x = me.x, y = me.y })
  cl.draw_clear("nothing")
  for i = 1, 10 do cl.draw_ring({ x = 1, y = i }, 1) end
  local ok1, e1 = pcall(cl.draw_ring, me, nil)
  local ok2, e2 = pcall(cl.draw_text, "x", "left")
  print("bad", ok1, e1, ok2, e2, (pcall(cl.draw_marker, nil)))
end
function on_event(ev) if ev.type == "blocked" then print(ev.command, ev.reason) end end)lua";

CL_TEST("draw: a script's drawings come out next to its commands at every level, and the extra ones are reported") {
  const auto s = duel();
  const base::Array<std::string> log;
  const auto host =
      hostFor(base::make<SceneLike>({s->ctx, s->world}), 0, DRAWS, base::make<HostSetup>({.level = AutomationLevel::base_, .log = log}));
  host->setSwitch(SwitchDomain::movement, false);
  const auto r = windowFor(base::make<SceneLike>({s->ctx, s->world}), host, 0);
  test::equal(host->haltReason(), base::none, host->haltReason().has() ? (*host->haltReason())->detail : "");
  test::equal(r->commands.length(), 0);
  test::equal(r->draws.filter([&](DrawOp d) { return base::toJson(d)["kind"] != base::Json("clear"); }).length(), DRAW_LIMITS()->perWindow);
  test::deepEqual(r->draws.slice(0, 6).map([&](DrawOp d) { return base::toJson(d)["kind"].asString(); }),
                  base::Array<std::string>{"ring", "marker", "line", "text", "text", "clear"});
  test::match(log[0], R"(^bad\tfalse\t.*radius must be a number\tfalse\t.*must be a unit, its handle or a point.*\tfalse$)");
  windowFor(base::make<SceneLike>({s->ctx, s->world}), host, 0);
  test::ok(log.includes("draw\ttooMany"), log.join(" | "));
  host->setPaused(true);
  test::deepEqual(windowFor(base::make<SceneLike>({s->ctx, s->world}), host, 0)->draws, base::Array<DrawOp>{}, "a paused script draws nothing");
}

CL_TEST("draw: the match is the same with drawings and without") {
  const auto plain = duel();
  const auto drawn = duel();
  const auto quiet = hostFor(base::make<SceneLike>({plain->ctx, plain->world}), 0,
                             R"lua(local cl = require("cyberlane") function on_window(v) cl.move(v.self.x + 1, v.self.y) end)lua");
  const auto busy = hostFor(
      base::make<SceneLike>({drawn->ctx, drawn->world}), 0,
      R"lua(local cl = require("cyberlane") function on_window(v) cl.move(v.self.x + 1, v.self.y) cl.draw_ring(v.self, 5) cl.draw_text("x", "center") end)lua");
  for (double w = 0; w < 10; w++) {
    const auto commands = windowFor(base::make<SceneLike>({drawn->ctx, drawn->world}), busy, 0)->commands;
    test::deepEqual(commands, windowFor(base::make<SceneLike>({plain->ctx, plain->world}), quiet, 0)->commands);
    sim::run(plain, 3);
    sim::run(drawn, 3);
  }
  test::equal(sim::hashWorld(drawn->world), sim::hashWorld(plain->world));
}

}  // namespace cl::script
