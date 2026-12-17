// Quick cast at the cursor: from a Program, the caster, the cursor and the unit under it, what the preview shows
// and which command a release sends. Pure, so that it runs the same in the frame loop and in tests. The checks
// mirror the core's cast checks (runtime.ts castProgram) where the client can know them; the server decides.
#pragma once

#include <string>

#include "base/base.h"
#include "client/game/holoShape.h"
#include "client/programs/model.h"
#include "sim/systems/commands.h"

namespace cl::client {

struct AimUnit {
  double id;
  double x;
  double y;
  double radius;
  std::string team;
  std::string kind;
};
CL_FIELDS(AimUnit, id, x, y, radius, team, kind);

struct AimInput {
  base::Ref<ProgramInfo> info;
  /** The caster (the predicted own Operative). */
  double sx;
  double sy;
  double selfId;
  double selfRadius;
  std::string myTeam;
  /** Ground point under the cursor. */
  double cx;
  double cy;
  /** Unit under the cursor (any team), or null. */
  base::Null<base::Ref<AimUnit>> hovered;
  double charges;
  double bandwidth;
  double energy;
  double integrity;
  /** Own Credits, for Programs that cost Credits per use. */
  double credits;
  bool disabled;
  bool rooted;
  bool busy;
  /** Recast stage the cast would be (0 = the first cast; further stages need no charge and no cost). */
  base::Opt<double> stage = base::none;
};
CL_FIELDS(AimInput, info, sx, sy, selfId, selfRadius, myTeam, cx, cy, hovered, charges, bandwidth, energy, integrity, credits, disabled, rooted, busy,
          stage);

struct AimResultShapes {
  HoloShape shape;
  bool main;
};
CL_FIELDS(AimResultShapes, shape, main);

struct AimResult {
  /** The command a release sends, or null if the client already knows the cast would be refused. */
  base::Null<base::Ref<sim::CommandCast>> cmd;
  /** Why it cannot be cast now (shown as the locked state and as a toast on release), or null. */
  base::Null<std::string> reason;
  /** What the preview draws; `main` carries the pattern, the others are guides (range rings, markers). */
  base::Array<base::Ref<AimResultShapes>> shapes;
  /** Unit the cast names, if any (drawn with a target marker). */
  base::Null<base::Ref<AimUnit>> target;
};
CL_FIELDS(AimResult, cmd, reason, shapes, target);

/** Plain words for the reasons a cast is refused, the core's and the client's. */
base::Record<std::string> CAST_REASON_TEXT();

/** The aim, range and shape of the cast `i` describes: the first cast or the pending recast stage. */
base::Ref<StageInfo> stageOf(base::Ref<AimInput> i);

/** Readiness the client can check before sending: charge, resources, control, an ongoing cast. */
base::Null<std::string> readiness(base::Ref<AimInput> i);

base::Ref<AimResult> aimCast(base::Ref<AimInput> i);

}  // namespace cl::client
