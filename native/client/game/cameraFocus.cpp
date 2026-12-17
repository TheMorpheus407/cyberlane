// Pure camera focus rule for discontinuous own-Operative relocations (Uplink, respawn, teleports, swaps, portals,
// rewinds). Zero DOM or three.js imports so node:test verifies the threshold, speed guard, easing, and handoff back
// to the player's own camera control directly.

#include "client/game/cameraFocus.h"

#include "base/inexact.h"

namespace cl::client {

/**
 * Single rule for all discontinuous relocations of the own Operative: returns the relocation whenever the rules move
 * the live Operative by more than `CAMERA_RELOCATE_THRESHOLD_M` metres faster than continuous movement allows (or
 * across an offline-to-alive respawn transition).
 */
base::Null<base::Ref<OwnRelocation>> detectOwnRelocation(base::Null<base::Ref<OwnMotionSample>> prev, base::Ref<OwnMotionSample> next,
                                                         double tickRate) {
  if (!prev || !next->alive) return base::none;
  const double distance = base::inexact::hypot(next->x - prev->x, next->y - prev->y);
  if (distance <= CAMERA_RELOCATE_THRESHOLD_M) return base::none;
  const double rate = base::max(1, tickRate);
  const double dt = base::max(1 / rate, (next->tick - prev->tick) / rate);
  const double maxContinuous = prev->alive ? CAMERA_MAX_CONTINUOUS_SPEED_MPS * dt : 0;
  if (distance <= maxContinuous) return base::none;
  return base::make<OwnRelocation>({.fromX = prev->x, .fromY = prev->y, .toX = next->x, .toY = next->y, .distance = distance});
}

/** Duration in seconds for an eased camera focus move across `distance` metres. */
double glideDurationFor(double distance) {
  return base::max(CAMERA_GLIDE_MIN_S, base::min(CAMERA_GLIDE_MAX_S, 0.18 + distance * 0.0022));
}

bool CameraFocusGlide::active() {
  return _active;
}

/** Starts an eased glide toward `(toX, toY)`, or resolves immediately if already centred there. */
bool CameraFocusGlide::start(double fromX, double fromY, double toX, double toY) {
  const double dist = base::inexact::hypot(toX - fromX, toY - fromY);
  startX = fromX;
  startY = fromY;
  targetX = toX;
  targetY = toY;
  elapsed = 0;
  if (dist < 0.25) {
    _active = false;
    return false;
  }
  duration = glideDurationFor(dist);
  _active = true;
  return true;
}

/** Cancels any glide in progress (e.g. an explicit minimap jump). */
void CameraFocusGlide::cancel() {
  _active = false;
}

/**
 * Advances the glide by `dt` seconds. While `follow` is provided (locked camera or centre key held), tracks the
 * live Operative smoothly into arrival; returns null once the glide is inactive so player control resumes.
 */
base::Null<base::Ref<GlideSample>> CameraFocusGlide::step(double dt, base::Null<base::Ref<StepFollow>> follow) {
  if (!_active) return base::none;
  if (follow) {
    targetX = follow->x;
    targetY = follow->y;
  }
  elapsed += base::max(0, dt);
  const double u = base::min(1, elapsed / duration);
  // Smoothstep avoids both a jarring initial snap and a hard stop on the arrival pad.
  const double e = u * u * (3 - 2 * u);
  if (u >= 1) {
    _active = false;
    return base::make<GlideSample>({.x = targetX, .y = targetY, .done = true});
  }
  return base::make<GlideSample>({
      .x = startX + (targetX - startX) * e,
      .y = startY + (targetY - startY) * e,
      .done = false,
  });
}

}  // namespace cl::client
