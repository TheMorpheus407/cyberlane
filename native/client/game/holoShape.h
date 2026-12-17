// HoloShape, HoloStyle (with HoloLook) of packages/client/src/game/holograms.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
#pragma once

#include "base/base.h"

namespace cl::client {

CL_ENUM(HoloLook, kinetic, tech, override, none);

CL_ENUM(HoloShapeTag, line, cone, circle, ring, target, range, bolt, shield);

/** A skillshot path from (x, y) along the unit direction (dx, dy): rectangle of `width` with an arrow head at the end. */
struct HoloShapeLine {
  HoloShapeTag kind = HoloShapeTag::line;
  double x;
  double y;
  double dx;
  double dy;
  double length;
  double width;
};
CL_FIELDS(HoloShapeLine, kind, x, y, dx, dy, length, width);
CL_TAG(HoloShapeLine, kind);

/** A sector with its apex at (x, y), opening `angle` degrees around (dx, dy), radius `range`. */
struct HoloShapeCone {
  HoloShapeTag kind = HoloShapeTag::cone;
  double x;
  double y;
  double dx;
  double dy;
  double range;
  double angle;
};
CL_FIELDS(HoloShapeCone, kind, x, y, dx, dy, range, angle);
CL_TAG(HoloShapeCone, kind);

struct HoloShapeCircle {
  HoloShapeTag kind = HoloShapeTag::circle;
  double x;
  double y;
  double radius;
};
CL_FIELDS(HoloShapeCircle, kind, x, y, radius);
CL_TAG(HoloShapeCircle, kind);

/** Area around the caster: a ring band from inner to outer. */
struct HoloShapeRing {
  HoloShapeTag kind = HoloShapeTag::ring;
  double x;
  double y;
  double inner;
  double outer;
};
CL_FIELDS(HoloShapeRing, kind, x, y, inner, outer);
CL_TAG(HoloShapeRing, kind);

/** Target marker on a unit: corner brackets / reticle around a unit of `radius`. */
struct HoloShapeTarget {
  HoloShapeTag kind = HoloShapeTag::target;
  double x;
  double y;
  double radius;
};
CL_FIELDS(HoloShapeTarget, kind, x, y, radius);
CL_TAG(HoloShapeTarget, kind);

/** Thin outline of a maximum cast range around the caster (no fill). */
struct HoloShapeRange {
  HoloShapeTag kind = HoloShapeTag::range;
  double x;
  double y;
  double radius;
};
CL_FIELDS(HoloShapeRange, kind, x, y, radius);
CL_TAG(HoloShapeRange, kind);

/** A travelling Program shot: a short bright bolt of `width` pointing along (dx, dy). */
struct HoloShapeBolt {
  HoloShapeTag kind = HoloShapeTag::bolt;
  double x;
  double y;
  double dx;
  double dy;
  double width;
  base::Opt<double> height = base::none;
  base::Opt<double> travel = base::none;
};
CL_FIELDS(HoloShapeBolt, kind, x, y, dx, dy, width, height, travel);
CL_TAG(HoloShapeBolt, kind);

/** A shield around a unit: hexagonal bubble outline of `radius`. */
struct HoloShapeShield {
  HoloShapeTag kind = HoloShapeTag::shield;
  double x;
  double y;
  double radius;
};
CL_FIELDS(HoloShapeShield, kind, x, y, radius);
CL_TAG(HoloShapeShield, kind);

using HoloShape =
    base::Union<HoloShapeLine, HoloShapeCone, HoloShapeCircle, HoloShapeRing, HoloShapeTarget, HoloShapeRange, HoloShapeBolt, HoloShapeShield>;

struct HoloStyle {
  /** Team colour. */
  double color;
  /** Pattern: the damage type, or "none" for shields, heals, buffs and movement. */
  HoloLook look;
  /** 0..1 overall strength; preview while aiming ~0.55, live zones ~0.7, flash on commit 1. */
  base::Opt<double> opacity = base::none;
  /** Enemy announcement aimed at you: dark halo, thicker pulsing outline, edges marching inwards, drawn above the rest. */
  base::Opt<bool> warn = base::none;
  /** Fill progress 0..1 for telegraphs: an inner shape grows to the outline; target brackets close in. */
  base::Opt<double> progress = base::none;
  /** Aim preview that is out of range or blocked: grey, dashed outline. */
  base::Opt<bool> invalid = base::none;
};
CL_FIELDS(HoloStyle, color, look, opacity, warn, progress, invalid);

}  // namespace cl::client
