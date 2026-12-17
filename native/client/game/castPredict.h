// Prediction of the own casts, the pattern of the predicted basic attack (attackPredict.ts) applied to Programs.
//
// Between the release of a Program key and the server's cast drawn at render time lie the wait for the command
// window, the view after it and the render delay (170 to 260 ms in the 4v4 modes, measured). The own Operative
// already lives in the present (predict.ts), so its casts are predicted there too: at the release the wind-up
// starts at the drawn Operative, and what the core will create when the wind-up ends (travelling shots, homing
// shots, zones, telegraphs, traps, the flash of an instant area) is drawn from then on, with the core's timing
// and geometry (the Program's own tree, walls from the core's grid). The core applies the cast at the next window
// boundary; the prediction runs ahead of it by that wait, exactly like the predicted movement.
//
// Only the own presentation is predicted: no hits, no damage numbers, no statuses on anyone. A predicted shot that
// stops at the first unit waits where it would meet a unit (it fades there without an impact); if the server's
// shot is later seen beyond that unit, the predicted shot flies on. Damage keeps coming from the server.
//
// Each prediction waits for the server's cast event (two command windows and 9 ticks, as the basic attack). It
// is taken back (faded out, in the refused style) when the server or the core refuses the command, when the core
// drops it for a later action in the same window, when the cast event does not come in time, or when the wind-up
// is interrupted before anything was created. Once the server's own shot or zone is in a view, the prediction is
// moved onto it (position, direction, timing) and the server's copy is not drawn a second time.
//
// Pure: no DOM, no three.js. The game feeds it the clock (estimated server tick of the present), the views, and
// the drawn positions; it hands back hologram shapes.
#pragma once

#include <string>

#include "base/base.h"
#include "client/game/holoShape.h"
#include "client/programs/model.h"
#include "sim/programs/types.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"

namespace cl::client {

/** Ticks a prediction waits for the server's cast event, on top of two command windows (as the basic attack). */
inline constexpr double CONFIRM_SLACK_TICKS = 9;

struct DrawnUnit {
  double id;
  double x;
  double y;
  double radius;
  std::string team;
  /** operative, drone, neutral or structure. */
  std::string kind;
};
CL_FIELDS(DrawnUnit, id, x, y, radius, team, kind);

struct CastAimInfoTarget {
  double id;
  double x;
  double y;
  double radius;
};
CL_FIELDS(CastAimInfoTarget, id, x, y, radius);

struct CastAimInfo {
  /** Caster position at the release (the predicted Operative). */
  double sx;
  double sy;
  /** Aim point the command carries (the cursor); for targeted casts the cursor as well. */
  double ax;
  double ay;
  /** Unit the cast names, with its drawn position at the release. */
  base::Null<base::Ref<CastAimInfoTarget>> target;
  /** The own team: shots stop at units of the sides they affect. */
  std::string team;
};
CL_FIELDS(CastAimInfo, sx, sy, ax, ay, target, team);

CL_ENUM(PieceTag, shot, homing, zone, area);

struct ShotPiece {
  PieceTag kind = PieceTag::shot;
  /** Estimated server tick (prediction's present) at which the shot leaves; it travels from then on. */
  double start;
  double ox;
  double oy;
  double dx;
  double dy;
  /** Metres per tick. */
  double speed;
  double range;
  double width;
  /** Stops at the first unit it affects (hit.first); piercing and returning shots fly through. */
  bool stopsAtUnit;
  bool returns;
  std::string side;
  base::Array<std::string> affects;
  /** Distance at which a wall ends it (the core's step-wise wall test), else the range. */
  double wall;
  /** Distance at which it waits at a unit it may hit, and that unit. */
  base::Null<double> held;
  double heldUnit;
  double heldMs;
  /** Units the server's shot was seen to pass. */
  base::Array<double> passed;
  /** Furthest distance drawn so far (the unit test sweeps from here). */
  double drawn;
  /** The shot ended (range, wall, the server's shot gone): it fades from here. */
  base::Null<double> endedMs;
  base::Null<double> serverId;
  double lastServerTick;
  double lastServerDist;
  double offX;
  double offY;
  /** Exact render-tick impact scheduled from the server's damage event (keeps bolt synchronized with hit flash). */
  base::Null<double> hitTick;
  double hitTarget;
  /** Live rendered distance along the shot ray when render-tick pacing is active. */
  base::Null<double> visualD;
  double lastDrawMs;
};
CL_FIELDS(ShotPiece, kind, start, ox, oy, dx, dy, speed, range, width, stopsAtUnit, returns, side, affects, wall, held, heldUnit, heldMs, passed,
          drawn, endedMs, serverId, lastServerTick, lastServerDist, offX, offY, hitTick, hitTarget, visualD, lastDrawMs);
CL_TAG(ShotPiece, kind);

struct HomingPiece {
  PieceTag kind = PieceTag::homing;
  double start;
  /** Metres per tick. */
  double speed;
  double target;
  double x;
  double y;
  bool started;
  double lastTick;
  base::Null<double> endedMs;
  base::Null<double> serverId;
};
CL_FIELDS(HomingPiece, kind, start, speed, target, x, y, started, lastTick, endedMs, serverId);
CL_TAG(HomingPiece, kind);

CL_ENUM(ZonePieceMode, zone, telegraph, trap);

struct ZonePiece {
  PieceTag kind = PieceTag::zone;
  ZonePieceMode mode;
  double start;
  /** Tick (present) at which it ends; a telegraph lands then. */
  double end;
  double x;
  double y;
  double radius;
  bool follow;
  base::Null<double> serverId;
  double offX;
  double offY;
};
CL_FIELDS(ZonePiece, kind, mode, start, end, x, y, radius, follow, serverId, offX, offY);
CL_TAG(ZonePiece, kind);

struct AreaPiece {
  PieceTag kind = PieceTag::area;
  double start;
  HoloShape shape;
  base::Null<double> startedMs;
};
CL_FIELDS(AreaPiece, kind, start, shape, startedMs);
CL_TAG(AreaPiece, kind);

using Piece = base::Union<ShotPiece, HomingPiece, ZonePiece, AreaPiece>;

CL_ENUM(PredictedCastState, pending, confirmed, takenBack);

struct PredictedCast {
  /** Command number of the cast (negative while it waits to be sent). */
  double n;
  std::string program;
  base::Ref<ProgramInfo> info;
  /** Recast stage the cast runs (0 = the first cast). */
  double stage;
  DamageLook look;
  /** Prediction's present at the release. */
  double t0;
  /** Ticks of wind-up. */
  double windup;
  /** Channel length in ticks (0 for other Programs). */
  double channel;
  base::Ref<CastAimInfo> aim;
  base::Array<Piece> pieces;
  PredictedCastState state;
  base::Null<double> takenBackMs;
  /** Tick at which the server applies the command (from the acknowledgement), and its window. */
  base::Null<double> applies;
  base::Null<double> window;
  /** The owner ended a channel early (moved, attacked, stopped). */
  base::Null<double> cutAt;
  /** For the measurements: a frame drew its wind-up / one of its objects. */
  bool drawnEffect;
  bool drawnObject;
  /** Optional render-tick synchronization (enabled only for OMA's non-projectile casts so wind-up & burst align to server hit). */
  base::Opt<bool> renderSynced = base::none;
  base::Opt<bool> renderUseEst = base::none;
  base::Opt<double> renderStartTick = base::none;
  base::Opt<double> renderHitTick = base::none;
  base::Opt<bool> renderReleased = base::none;
  /** Stable per-prediction serial so emitted predicted entities/zones keep their seam ids across renumbering. */
  double serial = 0;
};
CL_FIELDS(PredictedCast, n, program, info, stage, look, t0, windup, channel, aim, pieces, state, takenBackMs, applies, window, cutAt, drawnEffect,
          drawnObject, renderSynced, renderUseEst, renderStartTick, renderHitTick, renderReleased, serial);

struct DrawReport {
  /** Casts whose first visible effect / first object this frame drew. */
  base::Array<double> effect;
  base::Array<double> object;
};
CL_FIELDS(DrawReport, effect, object);

struct CastPredictorOptions {
  double tickRate;
  double windowTicks;
  /** Line test of the core's grid (open cells): travelling shots end at walls. */
  base::Fn<bool(double ax, double ay, double bx, double by)> lineClear;
  /** Map size: aim points are clamped to it like the core does. */
  double width;
  double height;
};
CL_FIELDS(CastPredictorOptions, tickRate, windowTicks, lineClear, width, height);

struct CastLevelResult {
  std::string slot;
  base::Ref<sim::CNode> node;
};
CL_FIELDS(CastLevelResult, slot, node);

/** The list a cast of `stage` runs at its release: the activation's `do` (or a channel's `onStart`), or a stage's `do`. */
base::Array<base::Ref<CastLevelResult>> castLevel(base::Ref<sim::CompiledProgram> prog, double stage);

/** Distance along a shot's path at which the core's step-wise wall test ends it (or the range). */
double wallDistance(base::Fn<bool(double ax, double ay, double bx, double by)> lineClear, double ox, double oy, double dx, double dy, double step,
                    double range);

struct WindupShapesCaster {
  double x;
  double y;
  double r;
};
CL_FIELDS(WindupShapesCaster, x, y, r);

struct WindupShapesAim {
  double x;
  double y;
};
CL_FIELDS(WindupShapesAim, x, y);

struct WindupShapesTarget {
  double x;
  double y;
  double r;
};
CL_FIELDS(WindupShapesTarget, x, y, r);

/**
 * The shapes of a wind-up at the caster: the aimed line, cone or circle, a target mark on a named unit, or a ring.
 * Shared with the drawing of other Operatives' wind-ups (programFx.ts).
 */
base::Array<HoloShape> windupShapes(base::Null<CastShape> shape, base::Ref<WindupShapesCaster> caster, base::Ref<WindupShapesAim> aim,
                                    base::Null<base::Ref<WindupShapesTarget>> target, bool named);

struct PlanCastResult {
  double delay;
  Piece piece;
};
CL_FIELDS(PlanCastResult, delay, piece);

/**
 * What the core creates when a cast of `info` (stage `stage`) is released at `aim`: the pieces with their delay in
 * ticks after the release. Mirrors the resolvers of the deliveries and world objects at cast level
 * (packages/sim/src/programs/blocks/del.ts, wld.ts; objects.ts); effects, movement and anything below a hit or a
 * condition are left to the server.
 */
base::Array<base::Ref<PlanCastResult>> planCast(base::Ref<ProgramInfo> info, double stage, base::Ref<CastAimInfo> aim,
                                                base::Ref<CastPredictorOptions> opts);

/** A wind-up shape fades in over the first third of the wind-up; its outline is at half strength from the start, so the area reads at once. */
double windupEaseIn(double progress);

struct CastPredictorStats {
  double predicted;
  double confirmed;
  double takenBack;
  double corrected;
  double resumed;
};
CL_FIELDS(CastPredictorStats, predicted, confirmed, takenBack, corrected, resumed);

struct BeginRenderSync {
  double startTick;
  double hitTick;
  base::Opt<bool> useEst = base::none;
};
CL_FIELDS(BeginRenderSync, startTick, hitTick, useEst);

struct ShotPosResult {
  double x;
  double y;
};
CL_FIELDS(ShotPosResult, x, y);

struct DrawSelf {
  double x;
  double y;
  double r;
};
CL_FIELDS(DrawSelf, x, y, r);

struct DrawUnitAtResult {
  double x;
  double y;
  double r;
};
CL_FIELDS(DrawUnitAtResult, x, y, r);

struct FirstUnitResult {
  double id;
  double at;
};
CL_FIELDS(FirstUnitResult, id, at);

class CastPredictor {
 public:
  const base::Array<base::Ref<PredictedCast>> casts = {};
  const base::Ref<CastPredictorStats> stats =
      base::make<CastPredictorStats>({.predicted = 0, .confirmed = 0, .takenBack = 0, .corrected = 0, .resumed = 0});

 private:
  const base::Ref<CastPredictorOptions> opts;
  /** Server handles of own shots and zones that a prediction stands for (not drawn again), with the last tick seen. */
  const base::Map<double, double> covered = {};
  /** Handles of own shots and zones that existed before a prediction could claim them. */
  const base::Set<double> known = {};
  double lastFrameMs = 0;
  double nextSerial = 0;

 public:
  explicit CastPredictor(base::Ref<CastPredictorOptions> opts);

  void contact(std::string program, double target);

 private:
  double confirmTicks();

 public:
  /** The release: the cast starts in the present. Returns the prediction. */
  base::Ref<PredictedCast> begin(double n, base::Ref<ProgramInfo> info, double stage, base::Ref<CastAimInfo> aim, double est,
                                 base::Opt<base::Ref<BeginRenderSync>> renderSync = base::none);

  /** Updates the authoritative render hit tick for a render-synced predicted cast. */
  void setRenderHitTick(double n, double hitTick);

  /** Releases a render-synced cast's instant area burst on the exact server hit frame. */
  void releaseRenderSynced(double n, double nowMs);

  /** Tick (present) until which the own Operative stands: the wind-up or channel of a cast that is not taken back. */
  double busyUntil();

  /**
   * Estimated tick before which a further cast would reach the core while an own wind-up or channel still runs
   * there (the core refuses it as busy: commands apply before the wind-up ends in the same tick). The server's
   * wind-up starts at the acknowledged tick; until the acknowledgement it is taken to start one window after the
   * release. On the client's clock, which lags the server's by the one-way delay, a cast sent from this tick on
   * arrives after the wind-up.
   */
  double serverBusyUntil();

  /** A command number assigned later (the cast waited for an earlier window to close). */
  void renumber(double from, double to);

  void ack(double n, double applies, double window);

 private:
  /** The lead of the prediction over the server for this cast, in ticks (0 until acknowledged). */
  double lead(base::Ref<PredictedCast> c);

 public:
  /**
   * The server's cast event for an own cast arrived (in a view). Returns true if a prediction stands for it: the
   * caller then does not draw the server's wind-up a second time.
   */
  bool confirm(base::Ref<sim::ViewEventCast> ev);

  /** The command was refused (by the server or the core), or dropped for a later action in its window. */
  bool takeBack(double n, double nowMs);

  /** Everything not confirmed yet is taken back (the own Operative went offline). */
  void takeBackAll(double nowMs);

  /**
   * The core ended a wind-up or channel of `program` without its effect (interrupted, target gone, died, rebuilt):
   * what the prediction had not created yet is taken back; what was already out stays as it is.
   */
  void castEnded(std::string program, double est, double nowMs);

  /** The owner moved, attacked or stopped: a channel ends there (the core does the same, runtime.ts). */
  void ownerActed(double est);

  /** Schedules exact render-tick contact for a predicted skillshot when the server's damage event arrives. */
  void scheduleHit(std::string program, double target, double tick);

  /** True if the server's shot or zone with this handle is shown by a prediction (do not draw it again). */
  bool covers(double handle);

  /**
   * A view arrived: matches the server's new own shots and zones to the predictions, moves the predictions onto
   * them, lets shots that waited at a unit fly on when the server's shot passed it, ends shots the server's shot
   * no longer exists for, and takes back predictions the server did not confirm in time.
   */
  void onView(base::Ref<sim::PlayerView> view, double est, double nowMs);

 private:
  bool finished(base::Ref<PredictedCast> c, double est, double nowMs);

  bool claimShot(base::Ref<sim::EntityView> e, double T, double est, double nowMs);

  /** Puts a predicted shot on the server's path and timing, keeping the drawn position (the offset fades out). */
  void moveOnto(base::Ref<PredictedCast> c, base::Ref<ShotPiece> p, base::Ref<sim::EntityView> e, double T, double nowMs);

  /** A server shot already claimed: a shot that waits at a unit flies on once the server's shot is past it. */
  void follow(base::Ref<sim::EntityView> e, double T);

  bool claimZone(base::Ref<sim::ZoneView> z, double T);

  base::Ref<ShotPosResult> shotPos(base::Ref<ShotPiece> p, double d);

 public:
  /**
   * One frame: hands every predicted shape to `out`. `self` is the drawn own Operative, `units` the drawn units
   * (other than the own Operative) a shot may meet, `unitAt` the drawn position of a unit by handle.
   */
  base::Ref<DrawReport> draw(double est, double nowMs, base::Null<base::Ref<DrawSelf>> self, base::Array<base::Ref<DrawnUnit>> units,
                             base::Fn<base::Null<base::Ref<DrawUnitAtResult>>(double id)> unitAt, double color,
                             base::Fn<void(HoloShape shape, base::Ref<HoloStyle> style, base::Opt<Piece> shot)> out,
                             base::Opt<double> renderTick = base::none);

 private:
  bool drawPiece(base::Ref<PredictedCast> c, Piece p, double est, double nowMs, double decay, base::Null<base::Ref<DrawSelf>> self,
                 base::Array<base::Ref<DrawnUnit>> units, base::Fn<base::Null<base::Ref<DrawUnitAtResult>>(double id)> unitAt, double color,
                 double fade, bool refused, base::Fn<void(HoloShape shape, base::Ref<HoloStyle> style, base::Opt<Piece> shot)> out,
                 base::Opt<double> renderTick = base::none);

  bool drawShot(base::Ref<PredictedCast> c, base::Ref<ShotPiece> p, double est, double nowMs, double decay, base::Null<base::Ref<DrawSelf>> self,
                base::Array<base::Ref<DrawnUnit>> units, base::Fn<base::Null<base::Ref<DrawUnitAtResult>>(double id)> unitAt, double color,
                double fade, bool refused, base::Fn<void(HoloShape shape, base::Ref<HoloStyle> style, base::Opt<Piece> shot)> out,
                base::Opt<double> renderTick = base::none);

  /** The first unit the shot would touch between distances `from` and `to` (entry distance), or null. */
  base::Null<base::Ref<FirstUnitResult>> firstUnit(base::Ref<ShotPiece> p, double from, double to, base::Array<base::Ref<DrawnUnit>> units,
                                                   std::string team);
};

}  // namespace cl::client
