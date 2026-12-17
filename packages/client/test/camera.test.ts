import assert from "node:assert/strict";
import test from "node:test";
import { CameraRig } from "../src/game/camera.ts";
import {
  CAMERA_GLIDE_MAX_S,
  CAMERA_GLIDE_MIN_S,
  CAMERA_RELOCATE_THRESHOLD_M,
  CameraFocusGlide,
  detectOwnRelocation,
  glideDurationFor,
} from "../src/game/cameraFocus.ts";

test("detectOwnRelocation: one rule triggers on Uplink, respawn, portals, swaps and rewinds over threshold, never walking/leaps/short blinks", () => {
  const rate = 30;
  // Normal walk (5 m/s over 2 ticks -> 0.33 m): ignored.
  assert.equal(detectOwnRelocation({ tick: 10, x: 50, y: 26, alive: true }, { tick: 12, x: 50.33, y: 26, alive: true }, rate), null);
  // Short tactical blink (5 m <= 8 m threshold): ignored so unlocked camera is not yanked inside viewport.
  assert.equal(detectOwnRelocation({ tick: 10, x: 50, y: 26, alive: true }, { tick: 11, x: 55, y: 26, alive: true }, rate), null);
  // Fast continuous leap (60 m/s across a delayed 6-tick packet -> 12 m over 0.20 s): below 65 m/s continuous bound, ignored.
  assert.equal(detectOwnRelocation({ tick: 10, x: 50, y: 26, alive: true }, { tick: 16, x: 62, y: 26, alive: true }, rate), null);
  // Portal / swap / rewind moving 14 m in one tick: triggers.
  const portal = detectOwnRelocation({ tick: 10, x: 50, y: 26, alive: true }, { tick: 11, x: 64, y: 26, alive: true }, rate);
  assert.ok(portal && Math.abs(portal.distance - 14) < 1e-6 && portal.toX === 64);
  // Uplink teleport from lane (112, 26) to base (18, 75) in one tick: triggers.
  const uplink = detectOwnRelocation({ tick: 200, x: 112, y: 26, alive: true }, { tick: 201, x: 18, y: 75, alive: true }, rate);
  assert.ok(uplink && uplink.distance > CAMERA_RELOCATE_THRESHOLD_M && uplink.toX === 18 && uplink.toY === 75);
  // Respawn transition (offline at lane death site -> alive at base spawn): same rule triggers regardless of respawn delay.
  const respawn = detectOwnRelocation({ tick: 200, x: 112, y: 26, alive: false }, { tick: 350, x: 18, y: 75, alive: true }, rate);
  assert.ok(respawn && respawn.toX === 18 && respawn.toY === 75);
  // Offline destination never triggers.
  assert.equal(detectOwnRelocation({ tick: 200, x: 112, y: 26, alive: true }, { tick: 201, x: 18, y: 75, alive: false }, rate), null);
});

test("CameraFocusGlide: eases smoothly without a hard cut, tracks live follow, and cancels on jumpTo", () => {
  const glide = new CameraFocusGlide();
  const dur = glideDurationFor(100);
  assert.ok(dur >= CAMERA_GLIDE_MIN_S && dur <= CAMERA_GLIDE_MAX_S);
  assert.equal(glide.start(120, 100, 18, 75), true);
  // First 1/60 s frame moves partially (eased), never a hard cut to destination.
  const first = glide.step(1 / 60, null);
  assert.ok(first && !first.done && first.x < 120 && first.x > 18);
  // Mid-glide is smoothly partway between start and target.
  const mid = glide.step(dur * 0.45, null);
  assert.ok(mid && !mid.done && mid.x < first.x && mid.x > 18);
  // Completing lands cleanly on destination and hands back control (subsequent steps return null).
  const end = glide.step(dur, null);
  assert.deepEqual(end, { x: 18, y: 75, done: true });
  assert.equal(glide.step(1 / 60, null), null);
  assert.equal(glide.active, false);
});

test("CameraRig relocation glide works when unlocked and hands player camera control back afterwards", () => {
  const rig = new CameraRig(16 / 9, 240, 150);
  const spawn = { x: 18, y: 75 };
  rig.jumpTo(120, 100);
  rig.focusOnRelocation(spawn.x, spawn.y);
  assert.equal(rig.gliding, true);
  // Held pan keys do not derail the arrival glide; frame 1 eases instead of cutting hard.
  rig.update(1 / 60, null, 1, -1, 24);
  assert.ok(rig.focusX < 120 && rig.focusX > spawn.x, `eased move on frame 1: ${rig.focusX}`);
  // Step through the glide duration at 60 fps until it lands on spawn.
  for (let i = 0; i < 30 && rig.gliding; i++) rig.update(1 / 60, null, 1, -1, 24);
  assert.equal(rig.gliding, false);
  assert.deepEqual({ x: rig.focusX, y: rig.focusY }, spawn);
  // Next frame: unlocked pan immediately continues under player control.
  rig.update(1 / 60, null, 1, -1, 24);
  assert.ok(rig.focusX > spawn.x && rig.focusY < spawn.y);

  // Locked follow case: glide tracks a moving Operative cleanly and hands over to follow.
  rig.jumpTo(120, 100);
  rig.focusOnRelocation(spawn.x, spawn.y);
  const moving = { x: spawn.x + 2, y: spawn.y };
  for (let i = 0; i < 30 && rig.gliding; i++) rig.update(1 / 60, moving, 0, 0, 24);
  assert.deepEqual({ x: rig.focusX, y: rig.focusY }, moving);
  const nextPos = { x: moving.x + 2, y: moving.y };
  rig.update(1 / 60, nextPos, 0, 0, 24);
  assert.ok(rig.focusX > moving.x && rig.focusX < nextPos.x);

  // Explicit minimap jump cancels any in-flight glide immediately.
  rig.focusOnRelocation(200, 100);
  assert.equal(rig.gliding, true);
  rig.jumpTo(60, 40);
  assert.equal(rig.gliding, false);
  assert.deepEqual({ x: rig.focusX, y: rig.focusY }, { x: 60, y: 40 });
});
