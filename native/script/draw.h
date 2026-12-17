// What a script draws for its own player: texts, rings, lines and markers with a colour and a lifetime. Drawings
// are the client's business alone. They never go to the server, never reach another player and never touch the
// rules core or its hash; the host only checks them and caps them, and the client draws them under its own
// rings, telegraphs and health bars and drops them when the script stops.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::script {

CL_ENUM(ScreenAnchor, top, center, bottom);

struct DrawAnchorScreen {
  ScreenAnchor screen;
};
CL_FIELDS(DrawAnchorScreen, screen);

struct DrawAnchorUnit {
  double unit;
};
CL_FIELDS(DrawAnchorUnit, unit);

struct DrawAnchorPoint {
  double x;
  double y;
};
CL_FIELDS(DrawAnchorPoint, x, y);

/** Where a drawing is: a place on the screen (texts only), a unit by its handle (the drawing follows it), a point of the map. */
using DrawAnchor = base::Union<DrawAnchorScreen, DrawAnchorUnit, DrawAnchorPoint>;

CL_ENUM(DrawingKind, text, ring, line, marker);

struct Drawing {
  DrawingKind kind;
  /** A drawing with a key replaces the live drawing with the same key. */
  base::Null<std::string> key;
  /** text and ring: where; line: from; marker: the unit. */
  DrawAnchor at;
  /** line: to. */
  base::Opt<DrawAnchor> to = base::none;
  base::Opt<std::string> text = base::none;
  /** ring: metres. */
  base::Opt<double> radius = base::none;
  /** "#rrggbb". */
  std::string color;
  /** The tick from which it is gone. */
  double until;
};
CL_FIELDS(Drawing, kind, key, at, to, text, radius, color, until);

CL_ENUM(DrawOpTag, clear);

struct DrawOpClear {
  DrawOpTag kind = DrawOpTag::clear;
  base::Null<std::string> key;
};
CL_FIELDS(DrawOpClear, kind, key);
CL_TAG(DrawOpClear, kind);

using DrawOp = base::Union<Drawing, DrawOpClear>;

struct DrawLimits {
  /** New drawings one window may send; the rest is refused. */
  double perWindow;
  /** Drawings alive at once in the client; a new one beyond it pushes out the oldest. */
  double live;
  double textChars;
  double keyChars;
  double radius;
  double seconds;
  double defaultSeconds;
};
CL_FIELDS(DrawLimits, perWindow, live, textChars, keyChars, radius, seconds, defaultSeconds);

base::Ref<DrawLimits> DRAW_LIMITS();

/** The colours a script may name; anything else is "#rrggbb" or white. */
base::Record<std::string> DRAW_COLORS();

struct ReadDrawsResult {
  base::Array<DrawOp> ops;
  double malformed;
  double tooMany;
};
CL_FIELDS(ReadDrawsResult, ops, malformed, tooMany);

/**
 * Reads what the script drew in one window, in order. A clear passes always; drawings pass up to the window's
 * share. Returns the operations and how many drawings were refused as malformed or as too many.
 */
base::Ref<ReadDrawsResult> readDraws(base::Json raw, double tick, double tickRate);

}  // namespace cl::script
