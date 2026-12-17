// MOBA camera: fixed pitch, no rotation, a narrow zoom range. It follows the own Operative while
// locked or while the centre key is held, otherwise it pans with the screen edge and the arrow keys.
import * as THREE from "three";
import { CameraFocusGlide } from "./cameraFocus.ts";

/** The game camera in one place (README, decision 81). Pitch in degrees above the ground, vertical field of view. */
export const CAMERA = { pitch: 52, fov: 35, zoomMin: 19, zoomMax: 33, zoomDefault: 24 };
export const ZOOM_MIN = CAMERA.zoomMin;
export const ZOOM_MAX = CAMERA.zoomMax;
const ZOOM_DEFAULT = CAMERA.zoomDefault;

export class CameraRig {
  readonly camera: THREE.PerspectiveCamera;
  /** Point on the ground the camera looks at (metres, map x and y). */
  focusX = 0;
  focusY = 0;
  distance = ZOOM_DEFAULT;
  private zoomGoal = ZOOM_DEFAULT;
  private readonly raycaster = new THREE.Raycaster();
  private readonly plane = new THREE.Plane(new THREE.Vector3(0, 1, 0), 0);
  private readonly width: number;
  private readonly height: number;
  private impactX = 1;
  private impactZ = 0;
  private impactAt = -Infinity;
  private impactPx = 5.5;
  private impactMs = 115;
  private ultPulseAt = -Infinity;
  private ultZoomDip = 0;
  private pitch = (CAMERA.pitch * Math.PI) / 180;
  private readonly glide = new CameraFocusGlide();

  constructor(aspect: number, mapWidth: number, mapHeight: number) {
    this.camera = new THREE.PerspectiveCamera(CAMERA.fov, aspect, 1, 400);
    this.width = mapWidth;
    this.height = mapHeight;
  }

  setAspect(aspect: number): void {
    this.camera.aspect = aspect;
    this.camera.updateProjectionMatrix();
  }

  jumpTo(x: number, y: number): void {
    this.glide.cancel();
    this.focusX = x;
    this.focusY = y;
    this.clamp();
    this.apply();
  }

  /**
   * Starts a quick eased camera move to `(x, y)` after any discontinuous own-Operative relocation
   * (Uplink, respawn, teleports, swaps, portals, rewinds). Player camera control resumes on arrival.
   */
  focusOnRelocation(x: number, y: number): void {
    const tx = Math.max(0, Math.min(this.width, x));
    const ty = Math.max(4, Math.min(this.height + 2, y));
    if (!this.glide.start(this.focusX, this.focusY, tx, ty)) {
      this.focusX = tx;
      this.focusY = ty;
      this.apply();
    }
  }

  get gliding(): boolean {
    return this.glide.active;
  }

  /**
   * Smoke run only (close-ups, benchmark): a fixed distance outside the player's range, or null to go back to it.
   * The pitch stays the game's.
   */
  debugDistance(d: number | null): void {
    this.zoomGoal = d ?? ZOOM_DEFAULT;
    this.distance = this.zoomGoal;
    this.apply();
  }

  /** Look pass only (the camera comparison stills): another pitch, field of view and distance; null restores the game's. */
  debugPose(pitchDeg: number | null, fov = CAMERA.fov, distance: number | null = null): void {
    this.pitch = ((pitchDeg ?? CAMERA.pitch) * Math.PI) / 180;
    this.camera.fov = pitchDeg === null ? CAMERA.fov : fov;
    this.camera.updateProjectionMatrix();
    this.debugDistance(pitchDeg === null ? null : distance);
  }

  /** Mouse wheel: one notch changes the distance by about 1.2 m, within the narrow range. */
  zoom(deltaY: number): void {
    this.zoomGoal = Math.max(ZOOM_MIN, Math.min(ZOOM_MAX, this.zoomGoal + Math.sign(deltaY) * 1.2));
  }

  /**
   * One frame. `follow` is the point to keep centred (own Operative) or null; `panX/panY` in -1..1 from edge and
   * keys, `speed` in metres per second.
   */
  update(seconds: number, follow: { x: number; y: number } | null, panX: number, panY: number, speed: number): void {
    this.distance += (this.zoomGoal - this.distance) * Math.min(1, seconds * 12);
    const step = this.glide.step(seconds, follow);
    if (step) {
      // Eased relocation glide holds off edge/key pan until arrival so the landing stays centred.
      this.focusX = step.x;
      this.focusY = step.y;
    } else if (follow) {
      // Stiff follow: the camera keeps the Operative centred without visible lag.
      const k = Math.min(1, seconds * 30);
      this.focusX += (follow.x - this.focusX) * k;
      this.focusY += (follow.y - this.focusY) * k;
    } else if (panX !== 0 || panY !== 0) {
      const s = speed * seconds * (this.distance / ZOOM_DEFAULT);
      this.focusX += panX * s;
      this.focusY += panY * s;
    }
    this.clamp();
    this.apply();
  }

  impact(now: number, dx = 1, dz = 0): void {
    this.kick(now, dx, dz, 5.5, 115, 300);
  }

  /** Readable directional micro-kick for combo finishers, heavy Programs, kills, and deaths (gated by `screenShake`). */
  kick(now: number, dx = 1, dz = 0, strengthPx = 4.5, durationMs = 115, cooldownMs = 120): void {
    if (now - this.impactAt < cooldownMs && strengthPx <= this.impactPx) return;
    const len = Math.hypot(dx, dz);
    this.impactAt = now;
    this.impactX = len > 1e-4 ? dx / len : 1;
    this.impactZ = len > 1e-4 ? dz / len : 0;
    this.impactPx = Math.min(8.5, Math.max(1.5, strengthPx));
    this.impactMs = Math.max(60, durationMs);
  }

  /** Brief damped camera zoom pulse + micro-shake for ultimate peaks; preserves the top-down MOBA play view cleanly. */
  ultPulse(now: number, zoomDipMetres = 1.35, shakePx = 6.2): void {
    this.ultPulseAt = now;
    this.ultZoomDip = Math.min(2.0, Math.max(0.4, zoomDipMetres));
    this.kick(now, 0.35, 0.94, shakePx, 175, 0);
  }

  drawImpact(now: number, viewportHeight: number, enabled: boolean): void {
    if (!enabled || viewportHeight <= 0) return;
    let moved = false;
    const t = Math.max(0, now - this.impactAt) / this.impactMs;
    if (t >= 0 && t < 1) {
      const metresPerPixel = (2 * this.distance * Math.tan((this.camera.fov * Math.PI) / 360)) / viewportHeight;
      // Crisp damped single-oscillation punch that settles back to exact focus with zero swim.
      const damp = (1 - t) * (1 - t);
      const wave = Math.cos(t * Math.PI * 1.5);
      const impulse = this.impactPx * metresPerPixel * damp * (0.65 + 0.35 * wave);
      this.camera.position.x += this.impactX * impulse;
      this.camera.position.z += (this.impactZ * impulse) / Math.max(0.5, Math.sin(this.pitch));
      moved = true;
    }
    const uElapsed = now - this.ultPulseAt;
    if (uElapsed >= 0 && uElapsed < 500 && this.ultZoomDip > 0.01) {
      // 115 ms punch in, 385 ms smooth cubic ease back to exact zoom distance.
      const dip =
        uElapsed < 115
          ? 1 - Math.pow(1 - uElapsed / 115, 2)
          : Math.pow(1 - (uElapsed - 115) / 385, 2.6);
      const pull = this.ultZoomDip * Math.max(0, dip);
      this.camera.position.y -= Math.sin(this.pitch) * pull;
      this.camera.position.z -= Math.cos(this.pitch) * pull;
      moved = true;
    }
    if (moved) this.camera.updateMatrixWorld();
  }

  private clamp(): void {
    this.focusX = Math.max(0, Math.min(this.width, this.focusX));
    this.focusY = Math.max(4, Math.min(this.height + 2, this.focusY));
  }

  private apply(): void {
    const d = this.distance;
    this.camera.position.set(this.focusX, Math.sin(this.pitch) * d, this.focusY + Math.cos(this.pitch) * d);
    this.camera.lookAt(this.focusX, 0, this.focusY);
    this.camera.updateMatrixWorld();
  }

  /** Ground point (map x, y) under a screen position in normalised device coordinates. */
  groundAt(ndcX: number, ndcY: number, height = 0): { x: number; y: number } | null {
    this.raycaster.setFromCamera(new THREE.Vector2(ndcX, ndcY), this.camera);
    this.plane.constant = -height;
    const hit = new THREE.Vector3();
    if (!this.raycaster.ray.intersectPlane(this.plane, hit)) return null;
    return { x: hit.x, y: hit.z };
  }

  get ray(): THREE.Ray {
    return this.raycaster.ray;
  }

  /** Screen position (CSS pixels) of a world point. */
  toScreen(x: number, h: number, y: number, w: number, hgt: number): { x: number; y: number; visible: boolean } {
    const v = new THREE.Vector3(x, h, y).project(this.camera);
    return { x: ((v.x + 1) / 2) * w, y: ((1 - v.y) / 2) * hgt, visible: v.z < 1 && Math.abs(v.x) < 1.2 && Math.abs(v.y) < 1.2 };
  }

  /** The four ground corners of the view, for the minimap. */
  footprint(): { x: number; y: number }[] {
    const pts: { x: number; y: number }[] = [];
    for (const [nx, ny] of [
      [-1, 1],
      [1, 1],
      [1, -1],
      [-1, -1],
    ]) {
      const p = this.groundAt(nx, ny);
      if (p) pts.push(p);
    }
    return pts;
  }
}
