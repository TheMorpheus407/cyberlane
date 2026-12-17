// What the player's own script drew (script-host draw.ts), kept from window to window and turned into what one
// frame shows: outlines on the ground and texts. Pure: units are looked up through a function handed in, so a
// drawing on a unit follows the unit as the frame draws it and waits while the unit is out of sight.
#include "client/scripts/overlayModel.h"

#include "base/inexact.h"
#include "script/draw.h"

namespace cl::client {

static base::Null<base::Ref<OverlayBody>> locate(script::DrawAnchor a, base::Fn<base::Null<base::Ref<OverlayBody>>(double handle)> body);

/** Metres: a line is a thin stroke, not an area. */
constexpr double LINE_WIDTH = 0.12;
/** Metres between a unit's edge and a text that follows it: the text stands below the unit's ring, not on it. */
constexpr double UNDER_GAP = 0.9;

static base::Null<base::Ref<OverlayBody>> locate(script::DrawAnchor a, base::Fn<base::Null<base::Ref<OverlayBody>>(double handle)> body) {
  if (const auto aUnit = a.tryAs<script::DrawAnchorUnit>()) return body(aUnit->unit);
  if (const auto aPoint = a.tryAs<script::DrawAnchorPoint>()) return base::make<OverlayBody>({.x = aPoint->x, .y = aPoint->y, .radius = 0});
  return base::none;
}

/** Takes a window's drawings in order: a clear removes, a key replaces, the oldest gives way beyond the cap. */
void ScriptOverlay::apply(base::Array<script::DrawOp> ops) {
  for (const auto& op : ops) {
    if (const auto opClear = op.tryAs<script::DrawOpClear>()) {
      live = opClear->key == base::none ? base::Array<base::Ref<script::Drawing>>{}
                                        : live.filter([&](base::Ref<script::Drawing> d) { return d->key != opClear->key; });
      continue;
    }
    const auto opDrawing = op.as<script::Drawing>();
    if (opDrawing->key != base::none) live = live.filter([&](base::Ref<script::Drawing> d) { return d->key != opDrawing->key; });
    live.push(opDrawing);
    if (live.length() > script::DRAW_LIMITS()->live) live.shift();
  }
}

/** The script stopped, paused or the match ended: nothing of it stays on the screen. */
void ScriptOverlay::clear() {
  live = base::Array<base::Ref<script::Drawing>>{};
}

double ScriptOverlay::size() {
  return live.length();
}

/** What to show at `tick` (the tick of the newest view); drawings whose time is over are dropped. */
base::Ref<OverlayFrame> ScriptOverlay::frame(double tick, base::Fn<base::Null<base::Ref<OverlayBody>>(double handle)> body) {
  live = live.filter([&](base::Ref<script::Drawing> d) { return d->until > tick; });
  const auto out = base::make<OverlayFrame>({.ground = {}, .texts = {}});
  for (const auto& d : live) {
    if (d->kind == script::DrawingKind::text && d->at.is<script::DrawAnchorScreen>()) {
      out->texts.push(base::make<OverlayText>(
          {.text = d->text.orElse(""), .color = d->color, .screen = d->at.as<script::DrawAnchorScreen>()->screen, .x = 0, .y = 0}));
      continue;
    }
    const auto at = locate(d->at, body);
    if (!at) continue;
    const double color = base::parseInt(base::slice(d->color, 1), 16);
    if (d->kind == script::DrawingKind::text) {
      out->texts.push(base::make<OverlayText>({.text = d->text.orElse(""),
                                               .color = d->color,
                                               .screen = base::none,
                                               .x = at->x,
                                               .y = d->at.is<script::DrawAnchorUnit>() ? at->y + at->radius + UNDER_GAP : at->y}));
    } else if (d->kind == script::DrawingKind::ring) {
      out->ground.push(base::make<OverlayFrameGround>(
          {.shape = base::make<GroundShapeRange>({.kind = GroundShapeTag::range, .x = at->x, .y = at->y, .radius = d->radius.orElse(1)}),
           .color = color}));
    } else if (d->kind == script::DrawingKind::marker) {
      out->ground.push(base::make<OverlayFrameGround>(
          {.shape = base::make<GroundShapeTarget>({.kind = GroundShapeTag::target, .x = at->x, .y = at->y, .radius = at->radius}), .color = color}));
    } else {
      const auto to = d->to ? locate(*d->to, body) : base::none;
      const double length = to ? base::inexact::hypot(to->x - at->x, to->y - at->y) : 0;
      if (!to || length < 0.05) continue;
      out->ground.push(base::make<OverlayFrameGround>({.shape = base::make<GroundShapeLine>({.kind = GroundShapeTag::line,
                                                                                             .x = at->x,
                                                                                             .y = at->y,
                                                                                             .dx = (to->x - at->x) / length,
                                                                                             .dy = (to->y - at->y) / length,
                                                                                             .length = length,
                                                                                             .width = LINE_WIDTH}),
                                                       .color = color}));
    }
  }
  return out;
}

}  // namespace cl::client
