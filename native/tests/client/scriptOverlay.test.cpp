#include "base/test.h"
#include "client/scripts/overlayModel.h"
#include "script/draw.h"

namespace cl::client {

static base::Ref<script::Drawing> ring(base::Null<std::string> key, double until, double unit = 1);
static base::Map<double, base::Ref<OverlayBody>> units();
static base::Null<base::Ref<OverlayBody>> body(double id);

static base::Ref<script::Drawing> ring(base::Null<std::string> key, double until, double unit) {
  return base::make<script::Drawing>({.kind = script::DrawingKind::ring,
                                      .key = key,
                                      .at = base::make<script::DrawAnchorUnit>({.unit = unit}),
                                      .radius = 6,
                                      .color = "#4fd8ff",
                                      .until = until});
}

static base::Map<double, base::Ref<OverlayBody>> units() {
  static thread_local const base::Map<double, base::Ref<OverlayBody>> value{{1, base::make<OverlayBody>({.x = 10, .y = 20, .radius = 0.5})},
                                                                            {2, base::make<OverlayBody>({.x = 14, .y = 20, .radius = 0.5})}};
  return value;
}

static base::Null<base::Ref<OverlayBody>> body(double id) {
  return units().get(id);
}

CL_TEST("script overlay: a key replaces, a clear removes, time runs out, and the oldest gives way beyond the cap") {
  const auto o = base::create<ScriptOverlay>();
  o->apply({ring("range", 10), ring("range", 12), ring(base::none, 11),
            base::make<script::Drawing>({.kind = script::DrawingKind::text,
                                         .key = "mode",
                                         .at = base::make<script::DrawAnchorScreen>({.screen = script::ScreenAnchor::top}),
                                         .text = "ENGAGE",
                                         .color = "#ff5a5a",
                                         .until = 12})});
  test::equal(o->size(), 3, "the second range ring replaced the first");
  const auto f = o->frame(10, body);
  test::deepEqual(f->ground.map([](base::Ref<OverlayFrameGround> g) { return g->shape; }),
                  base::Array<GroundShape>{base::make<GroundShapeRange>({.x = 10, .y = 20, .radius = 6}),
                                           base::make<GroundShapeRange>({.x = 10, .y = 20, .radius = 6})});
  test::deepEqual(f->texts, base::Array<base::Ref<OverlayText>>{base::make<OverlayText>(
                                {.text = "ENGAGE", .color = "#ff5a5a", .screen = script::ScreenAnchor::top, .x = 0, .y = 0})});
  test::equal(o->frame(11, body)->ground.length(), 1, "the unkeyed ring's time is over");
  o->apply({base::make<script::DrawOpClear>({.key = "mode"})});
  test::equal(o->frame(11, body)->texts.length(), 0);
  o->apply({base::make<script::DrawOpClear>({.key = base::none})});
  test::equal(o->size(), 0);
  base::Array<script::DrawOp> ops;
  for (double i = 0; i < script::DRAW_LIMITS()->live + 5; i++) ops.push(ring(base::none, 100 + i));
  o->apply(ops);
  test::equal(o->size(), script::DRAW_LIMITS()->live);
  test::equal(o->frame(104, body)->ground.length(), script::DRAW_LIMITS()->live, "the five oldest went first");
  o->clear();
  test::equal(o->frame(0, body)->ground.length(), 0);
}

CL_TEST("script overlay: drawings follow their unit, wait while it is out of sight, and become hologram outlines") {
  const auto o = base::create<ScriptOverlay>();
  o->apply({base::make<script::Drawing>({.kind = script::DrawingKind::marker,
                                         .key = base::none,
                                         .at = base::make<script::DrawAnchorUnit>({.unit = 2}),
                                         .color = "#ff5a5a",
                                         .until = 50}),
            base::make<script::Drawing>({.kind = script::DrawingKind::line,
                                         .key = base::none,
                                         .at = base::make<script::DrawAnchorUnit>({.unit = 1}),
                                         .to = script::DrawAnchor(base::make<script::DrawAnchorUnit>({.unit = 2})),
                                         .color = "#ffe066",
                                         .until = 50}),
            base::make<script::Drawing>({.kind = script::DrawingKind::line,
                                         .key = base::none,
                                         .at = base::make<script::DrawAnchorUnit>({.unit = 1}),
                                         .to = script::DrawAnchor(base::make<script::DrawAnchorPoint>({.x = 10, .y = 20})),
                                         .color = "#ffe066",
                                         .until = 50}),
            base::make<script::Drawing>({.kind = script::DrawingKind::text,
                                         .key = base::none,
                                         .at = base::make<script::DrawAnchorUnit>({.unit = 1}),
                                         .text = "me",
                                         .color = "#f2f4f8",
                                         .until = 50}),
            base::make<script::Drawing>({.kind = script::DrawingKind::ring,
                                         .key = base::none,
                                         .at = base::make<script::DrawAnchorUnit>({.unit = 3}),
                                         .radius = 2,
                                         .color = "#f2f4f8",
                                         .until = 50})});
  const auto f = o->frame(0, body);
  test::deepEqual(
      f->ground,
      base::Array<base::Ref<OverlayFrameGround>>{
          base::make<OverlayFrameGround>({.shape = base::make<GroundShapeTarget>({.x = 14, .y = 20, .radius = 0.5}), .color = 0xff5a5a}),
          base::make<OverlayFrameGround>(
              {.shape = base::make<GroundShapeLine>({.x = 10, .y = 20, .dx = 1, .dy = 0, .length = 4, .width = 0.12}), .color = 0xffe066})},
      "a line of no length and a ring on a unit out of sight are not drawn");
  test::deepEqual(
      f->texts,
      base::Array<base::Ref<OverlayText>>{base::make<OverlayText>({.text = "me", .color = "#f2f4f8", .screen = base::none, .x = 10, .y = 21.4})},
      "under the unit's ring");
  units().set(3, base::make<OverlayBody>({.x = 1, .y = 1, .radius = 0.5}));
  test::equal(o->frame(0, body)->ground.length(), 3, "the ring appears when its unit is seen again");
  units().del(3);
}

}  // namespace cl::client
