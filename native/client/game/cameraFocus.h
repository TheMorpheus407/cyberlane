// Pure camera focus rule for discontinuous own-Operative relocations (Uplink, respawn, teleports, swaps, portals,
// rewinds). Zero DOM or three.js imports so node:test verifies the threshold, speed guard, easing, and handoff back
// to the player's own camera control directly.

#pragma once

#include "base/base.h"

namespace cl::client {

/** Minimum discontinuous server displacement (metres) that triggers an eased camera focus move. */
inline constexpr double CAMERA_RELOCATE_THRESHOLD_M = 8;

/** Upper bound on continuous rule travel speed (m/s; above max 60 m/s leaps so delayed packets never false-trigger). */
inline constexpr double CAMERA_MAX_CONTINUOUS_SPEED_MPS = 65;

/** Duration bounds (seconds) of the quick eased focus move after a discontinuous relocation. */
inline constexpr double CAMERA_GLIDE_MIN_S = 0.20;
inline constexpr double CAMERA_GLIDE_MAX_S = 0.34;

/** Own Operative sample from a server view. */
struct OwnMotionSample {
  double tick;
  double x;
  double y;
  bool alive;
};
CL_FIELDS(OwnMotionSample, tick, x, y, alive);

/** Detected discontinuous relocation of the own Operative by the rules. */
struct OwnRelocation {
  double fromX;
  double fromY;
  double toX;
  double toY;
  double distance;
};
CL_FIELDS(OwnRelocation, fromX, fromY, toX, toY, distance);

/**
 * Single rule for all discontinuous relocations of the own Operative: returns the relocation whenever the rules move
 * the live Operative by more than `CAMERA_RELOCATE_THRESHOLD_M` metres faster than continuous movement allows (or
 * across an offline-to-alive respawn transition).
 */
base::Null<base::Ref<OwnRelocation>> detectOwnRelocation(base::Null<base::Ref<OwnMotionSample>> prev, base::Ref<OwnMotionSample> next,
                                                         double tickRate);

/** Duration in seconds for an eased camera focus move across `distance` metres. */
double glideDurationFor(double distance);

struct GlideSample {
  double x;
  double y;
  /** True on the final frame that lands on the destination, after which player camera control resumes. */
  bool done;
};
CL_FIELDS(GlideSample, x, y, done);

struct StepFollow {
  double x;
  double y;
};
CL_FIELDS(StepFollow, x, y);

/** One-shot eased focus glide from the camera's current focus to a relocation landing spot. */
class CameraFocusGlide {
 private:
  bool _active = false;
  double startX = 0;
  double startY = 0;
  double targetX = 0;
  double targetY = 0;
  double elapsed = 0;
  double duration = CAMERA_GLIDE_MIN_S;

 public:
  bool active();

  /** Starts an eased glide toward `(toX, toY)`, or resolves immediately if already centred there. */
  bool start(double fromX, double fromY, double toX, double toY);

  /** Cancels any glide in progress (e.g. an explicit minimap jump). */
  void cancel();

  /**
   * Advances the glide by `dt` seconds. While `follow` is provided (locked camera or centre key held), tracks the
   * live Operative smoothly into arrival; returns null once the glide is inactive so player control resumes.
   */
  base::Null<base::Ref<GlideSample>> step(double dt, base::Null<base::Ref<StepFollow>> follow);
};

}  // namespace cl::client
