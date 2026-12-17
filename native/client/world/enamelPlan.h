#pragma once

#include <string>

#include "base/base.h"
#include "client/game/point.h"
#include "client/world/fields.h"
#include "client/world/streetPlan.h"

namespace cl::client {

CL_ENUM(RoadPrintMotif, shoulder, dash, hazard, chevron, station, exchange);
base::Array<RoadPrintMotif> motifs();
inline const std::string alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

struct RoadPrint : Point {
  RoadPrintMotif motif;
  double width;
  double depth;
  double angle;
  double opacity;
};
CL_FIELDS_EXTENDS(RoadPrint, Point, motif, width, depth, angle, opacity);

struct Inscription : Point {
  std::string text;
  double size;
  double angle;
  double opacity;
};
CL_FIELDS_EXTENDS(Inscription, Point, text, size, angle, opacity);

inline constexpr double glyphAdvance = .68;
inline constexpr double spaceAdvance = .44;

double textWidth(std::string text, double size);

/** A legible inscription needs pavement under both ends even when its lane curves. */
bool supportedPrint(base::Ref<Inscription> p, base::Ref<Field> walk);

struct EnamelPlanResult {
  base::Array<base::Ref<RoadPrint>> marks;
  base::Array<base::Ref<Inscription>> labels;
};
CL_FIELDS(EnamelPlanResult, marks, labels);

base::Ref<EnamelPlanResult> enamelPlan(base::Ref<StreetPlan> plan, base::Ref<Field> walk);

}  // namespace cl::client
