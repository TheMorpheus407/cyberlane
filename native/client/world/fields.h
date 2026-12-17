#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"

namespace cl::client {

/** Sample spacing of the walkable field (metres) and the clamp of its distances (stored as bytes over +-RANGE). */
inline constexpr double FIELD_STEP = 0.25;
inline constexpr double FIELD_RANGE = 2.5;
/** Sample spacing of the floor-kind field. */
inline constexpr double CLASS_STEP = 0.5;
/** Height of a building block with its parapet, the roof under the parapet, depth of a block edge module. */
inline constexpr double BLOCK_HEIGHT = 1.0;
inline constexpr double ROOF_Y = 0.895;
inline constexpr double WALL_DEPTH = 0.6;

struct Clip {
  double floorMax;
  double roofMin;
  double wallMin;
};
CL_FIELDS(Clip, floorMax, roofMin, wallMin);

/** Pixel clips of the kit shader (metres of walkable distance): floors end, roofs start, walls are cut. */
base::Ref<Clip> CLIP();

CL_ENUM(FloorKind, lane, alley, trench, base_);

/** The four floors of the kit; `pit` (Relay, Wrecker) takes the trench floor, links and pockets the alley floor. */
base::Array<FloorKind> FLOOR_KINDS();
base::Record<std::string, FloorKind> FLOOR_PART();
base::Record<FloorKind> TAG_KIND();

struct Field {
  double cols;
  double rows;
  double step;
  double range;
  /** Signed distance to the walkable area at sample centres; negative inside, clamped to +-range. */
  base::Float32Array d;
};
CL_FIELDS(Field, cols, rows, step, range, d);

double shapeDistance(sim::WalkShape s, double x, double y);

base::Ref<Field> walkField(base::Ref<sim::MapData> map, double step = FIELD_STEP, double range = FIELD_RANGE);

/** The area each floor kind shows on: its shapes minus the shapes of higher rank (max of the two distances). */
base::Record<base::Ref<Field>, FloorKind> kindFields(base::Ref<sim::MapData> map, double step = CLASS_STEP, double range = FIELD_RANGE);

/** Bilinear sample of a field at a point (outside: +range). */
double sampleField(base::Ref<Field> f, double x, double y);

/** Independently filtered material masks can all miss a sharp seam inside the finer walk contour. */
base::Opt<FloorKind> floorMaterialAt(double walkDistance, base::Record<base::Ref<Field>, FloorKind> kinds, double x, double y);

/** The field as the bytes of the texture the shaders sample (0 = -range, 255 = +range). */
base::Uint8Array fieldBytes(base::Ref<Field> f);

/** A field rebuilt from its texture bytes: what the GPU samples (8-bit quantised, then bilinear). */
base::Ref<Field> fieldFromBytes(base::Uint8Array bytes, base::Ref<Field> like, double stride = 1, double channel = 0);

/** The exact signed distance to the walkable area at a point (all shapes). */
double exactDistance(base::Ref<sim::MapData> map, double x, double y);

}  // namespace cl::client
