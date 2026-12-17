// What the player's own script drew (script-host draw.ts), kept from window to window and turned into what one
// frame shows: outlines on the ground and texts. Pure: units are looked up through a function handed in, so a
// drawing on a unit follows the unit as the frame draws it and waits while the unit is out of sight.
#pragma once

#include <string>

#include "base/base.h"
#include "script/draw.h"

namespace cl::client {

struct OverlayBody {
  double x;
  double y;
  double radius;
};
CL_FIELDS(OverlayBody, x, y, radius);

CL_ENUM(GroundShapeTag, range, line, target);

struct GroundShapeRange {
  GroundShapeTag kind = GroundShapeTag::range;
  double x;
  double y;
  double radius;
};
CL_FIELDS(GroundShapeRange, kind, x, y, radius);
CL_TAG(GroundShapeRange, kind);

struct GroundShapeLine {
  GroundShapeTag kind = GroundShapeTag::line;
  double x;
  double y;
  double dx;
  double dy;
  double length;
  double width;
};
CL_FIELDS(GroundShapeLine, kind, x, y, dx, dy, length, width);
CL_TAG(GroundShapeLine, kind);

struct GroundShapeTarget {
  GroundShapeTag kind = GroundShapeTag::target;
  double x;
  double y;
  double radius;
};
CL_FIELDS(GroundShapeTarget, kind, x, y, radius);
CL_TAG(GroundShapeTarget, kind);

/** The outline shapes of the hologram layer (game/holograms.ts) a script's drawing becomes. */
using GroundShape = base::Union<GroundShapeRange, GroundShapeLine, GroundShapeTarget>;

struct OverlayText {
  std::string text;
  /** "#rrggbb". */
  std::string color;
  /** A place on the screen; null for a text on the map at x, y. */
  base::Null<script::ScreenAnchor> screen;
  double x;
  double y;
};
CL_FIELDS(OverlayText, text, color, screen, x, y);

struct OverlayFrameGround {
  GroundShape shape;
  double color;
};
CL_FIELDS(OverlayFrameGround, shape, color);

struct OverlayFrame {
  base::Array<base::Ref<OverlayFrameGround>> ground;
  base::Array<base::Ref<OverlayText>> texts;
};
CL_FIELDS(OverlayFrame, ground, texts);

class ScriptOverlay {
 private:
  base::Array<base::Ref<script::Drawing>> live;

 public:
  /** Takes a window's drawings in order: a clear removes, a key replaces, the oldest gives way beyond the cap. */
  void apply(base::Array<script::DrawOp> ops);

  /** The script stopped, paused or the match ended: nothing of it stays on the screen. */
  void clear();

  double size();

  /** What to show at `tick` (the tick of the newest view); drawings whose time is over are dropped. */
  base::Ref<OverlayFrame> frame(double tick, base::Fn<base::Null<base::Ref<OverlayBody>>(double handle)> body);
};

}  // namespace cl::client
