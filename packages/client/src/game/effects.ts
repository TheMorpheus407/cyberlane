// Short-lived feedback: click markers, death bursts, muzzle flashes, range circles, floating numbers.
import * as THREE from "three";
import { groundRingDepth } from "./structureModels.ts";
import { GOLD, MARKER_AMOVE, MARKER_ATTACK, MARKER_MOVE, TOWER_RANGE } from "./colors.ts";
import type { CameraRig } from "./camera.ts";
import { numberBounds, placeNumber } from "./combatNumberLayout.ts";
import type { ScreenBounds } from "./hud/transientLayoutModel.ts";
import { LastHitCreditView } from "./vfxLastHit.ts";
import { LAST_HIT_CREDIT_HEIGHT, lastHitCreditDestination } from "./vfxLastHitModel.ts";

type Position = { x: number; y: number };
const creditLabel = (amount: number): string => `+${Math.round(amount)} CR`;

interface Marker {
  mesh: THREE.Mesh;
  born: number;
  life: number;
  from: number;
  to: number;
  follow: (() => { x: number; y: number } | null) | null;
}

interface FloatText {
  el: HTMLDivElement;
  x: number;
  y: number;
  h: number;
  born: number;
  life: number;
  rise: number;
}

export class Effects {
  private readonly markers: Marker[] = [];
  private readonly texts: FloatText[] = [];
  private readonly lastHitCredits: LastHitCreditView;
  private readonly pendingDroneRewards: { position: Position; amount: number }[] = [];
  private readonly ring = new THREE.RingGeometry(0.82, 1, 48).rotateX(-Math.PI / 2);
  private readonly disc = new THREE.CircleGeometry(1, 24).rotateX(-Math.PI / 2);
  private readonly circles = new Map<string, THREE.LineLoop>();
  private readonly scene: THREE.Scene;
  private readonly overlay: HTMLElement;
  /** Set when a marker was spawned and not yet drawn, for the click-to-screen measurement. */
  pendingInput: number | null = null;

  constructor(scene: THREE.Scene, overlay: HTMLElement, balance: HTMLElement) {
    this.scene = scene;
    this.overlay = overlay;
    this.lastHitCredits = new LastHitCreditView(balance);
  }

  private spawn(geo: THREE.BufferGeometry, color: number, x: number, y: number, h: number, life: number, from: number, to: number, opacity = 1): Marker {
    const mesh = new THREE.Mesh(geo, new THREE.MeshBasicMaterial({ color, transparent: true, opacity, ...(geo === this.ring ? groundRingDepth : { depthWrite: false }) }));
    mesh.position.set(x, h, y);
    mesh.scale.setScalar(from);
    mesh.renderOrder = 5;
    this.scene.add(mesh);
    const m: Marker = { mesh, born: performance.now(), life, from, to, follow: null };
    this.markers.push(m);
    return m;
  }

  /** Ground click: a ring that closes onto the point. */
  moveMarker(x: number, y: number): void {
    this.spawn(this.ring, MARKER_MOVE, x, y, 0.05, 340, 1.15, 0.22);
    this.spawn(this.disc, MARKER_MOVE, x, y, 0.04, 220, 0.28, 0.06, 0.9);
  }

  /** Attack-move: two orange rings that close onto the point one after the other; the plain move is a teal ring with a dot. */
  attackMoveMarker(x: number, y: number): void {
    this.spawn(this.ring, MARKER_AMOVE, x, y, 0.045, 480, 0.7, 0.25, 0.8);
    this.spawn(this.ring, MARKER_AMOVE, x, y, 0.05, 360, 1.3, 0.25);
  }

  /** Attack order: a red ring that locks onto the target and follows it briefly. */
  attackMarker(radius: number, follow: () => { x: number; y: number } | null): void {
    const p = follow();
    if (!p) return;
    const m = this.spawn(this.ring, MARKER_ATTACK, p.x, p.y, 0.06, 380, radius + 0.9, radius + 0.25);
    m.follow = follow;
  }

  refusedMarker(x: number, y: number): void {
    this.spawn(this.ring, 0x777777, x, y, 0.05, 300, 0.6, 0.6, 0.7);
  }

  burst(x: number, y: number, color: number, size: number): void {
    this.spawn(this.ring, color, x, y, 0.1, 420, size * 0.4, size * 1.6, 0.9);
  }

  flash(x: number, y: number, h: number, color: number): void {
    this.spawn(this.disc, color, x, y, h, 110, 0.35, 0.05, 0.9);
  }

  /** Floating text rising from a world point. */
  text(x: number, y: number, h: number, text: string, cls: string, life = 900): void {
    const el = document.createElement("div");
    el.className = `float ${cls}`;
    el.textContent = text;
    this.overlay.appendChild(el);
    this.texts.push({ el, x, y, h, born: performance.now(), life, rise: cls === "gold" ? 1.4 : 1 });
  }

  credits(x: number, y: number, amount: number, source: "lastHit" | "elimination" | "wrecker" | "other" = "other"): void {
    const label = amount > 0 ? creditLabel(amount) : "Last hit";
    const height = source === "wrecker" ? 3.8 : source === "elimination" ? 3.05 : source === "lastHit" ? LAST_HIT_CREDIT_HEIGHT : 1.6;
    this.text(x, y, height, label, amount > 0 ? "gold" : "denied", 1100);
  }

  showOffscreenDroneReward(amount: number, position: Position | undefined, rig: CameraRig, width: number, height: number): boolean {
    const point = position ? rig.toScreen(position.x, LAST_HIT_CREDIT_HEIGHT, position.y, width, height) : null;
    if (lastHitCreditDestination(point, width, height) === "world") return false;
    this.lastHitCredits.show(creditLabel(amount));
    return true;
  }

  queueDroneReward(amount: number, position: Position): void {
    this.pendingDroneRewards.push({ position, amount });
  }

  /** A named circle on the ground, kept until hidden: tower range, own attack range. */
  circle(name: string, x: number, y: number, r: number, color: number, opacity: number): void {
    let c = this.circles.get(name);
    if (!c) {
      const pts: THREE.Vector3[] = [];
      for (let i = 0; i < 96; i++) {
        const a = (i / 96) * Math.PI * 2;
        pts.push(new THREE.Vector3(Math.cos(a), 0, Math.sin(a)));
      }
      c = new THREE.LineLoop(new THREE.BufferGeometry().setFromPoints(pts), new THREE.LineBasicMaterial({ color, transparent: true, opacity, ...groundRingDepth }));
      c.renderOrder = 4;
      this.scene.add(c);
      this.circles.set(name, c);
    }
    (c.material as THREE.LineBasicMaterial).color.setHex(color);
    (c.material as THREE.LineBasicMaterial).opacity = opacity;
    c.position.set(x, 0.08, y);
    c.scale.setScalar(r);
    c.visible = true;
  }

  hideCircle(name: string): void {
    const c = this.circles.get(name);
    if (c) c.visible = false;
  }

  hideCirclesExcept(keep: Set<string>): void {
    for (const [name, c] of this.circles) if (!keep.has(name)) c.visible = false;
    for (const [name, l] of this.lines) if (!keep.has(`line:${name}`)) l.mesh.visible = false;
  }

  /**
   * A named dashed aim line from a point in the air (a tower's muzzle) to a point near the ground, kept until hidden
   * (`hideCirclesExcept` with `line:<name>`). A flat ribbon turned towards the camera, 6 cm wide.
   */
  line(name: string, from: THREE.Vector3, bx: number, bh: number, by: number, color: number, opacity: number): void {
    let l = this.lines.get(name);
    if (!l) {
      const geo = new THREE.BufferGeometry();
      geo.setAttribute("position", new THREE.BufferAttribute(new Float32Array(64 * 18), 3));
      const mesh = new THREE.Mesh(geo, new THREE.MeshBasicMaterial({ color, transparent: true, opacity, depthWrite: false, side: THREE.DoubleSide }));
      mesh.frustumCulled = false;
      mesh.renderOrder = 6;
      this.scene.add(mesh);
      l = { mesh, a: new THREE.Vector3(), b: new THREE.Vector3() };
      this.lines.set(name, l);
    }
    l.a.copy(from);
    l.b.set(bx, bh, by);
    const mat = l.mesh.material as THREE.MeshBasicMaterial;
    mat.color.setHex(color);
    mat.opacity = opacity;
    l.mesh.visible = true;
  }

  private readonly lines = new Map<string, { mesh: THREE.Mesh; a: THREE.Vector3; b: THREE.Vector3 }>();

  private ribbon(l: { mesh: THREE.Mesh; a: THREE.Vector3; b: THREE.Vector3 }, camera: THREE.Camera): void {
    const pos = l.mesh.geometry.getAttribute("position") as THREE.BufferAttribute;
    const arr = pos.array as Float32Array;
    const d = new THREE.Vector3().subVectors(l.b, l.a);
    const len = d.length();
    const dir = d.clone().normalize();
    const mid = new THREE.Vector3().addVectors(l.a, l.b).multiplyScalar(0.5);
    const toCam = new THREE.Vector3().subVectors(camera.position, mid).normalize();
    const side = new THREE.Vector3().crossVectors(dir, toCam).normalize().multiplyScalar(0.072);
    let n = 0;
    const dash = 0.43;
    for (let s = 0; s < len && n < 64; s += dash * 1.8) {
      const p0 = l.a.clone().addScaledVector(dir, s);
      const p1 = l.a.clone().addScaledVector(dir, Math.min(len, s + dash));
      const q = [p0.clone().sub(side), p0.clone().add(side), p1.clone().add(side), p1.clone().sub(side)];
      const tri = [q[0], q[1], q[2], q[0], q[2], q[3]];
      tri.forEach((v, j) => {
        arr[n * 18 + j * 3] = v.x;
        arr[n * 18 + j * 3 + 1] = v.y;
        arr[n * 18 + j * 3 + 2] = v.z;
      });
      n++;
    }
    l.mesh.geometry.setDrawRange(0, n * 6);
    pos.needsUpdate = true;
  }

  update(now: number, rig: CameraRig, width: number, height: number, receipts: ScreenBounds[] = []): void {
    // The camera can leave the lane between receipt and the interpolated hit frame.
    for (const { position, amount } of this.pendingDroneRewards) {
      if (!this.showOffscreenDroneReward(amount, position, rig, width, height)) this.credits(position.x, position.y, amount, "lastHit");
    }
    this.pendingDroneRewards.length = 0;
    for (const l of this.lines.values()) if (l.mesh.visible) this.ribbon(l, rig.camera);
    for (let i = this.markers.length - 1; i >= 0; i--) {
      const m = this.markers[i];
      const t = (now - m.born) / m.life;
      if (t >= 1) {
        this.scene.remove(m.mesh);
        (m.mesh.material as THREE.Material).dispose();
        this.markers.splice(i, 1);
        continue;
      }
      const e = 1 - (1 - t) * (1 - t);
      m.mesh.scale.setScalar(m.from + (m.to - m.from) * e);
      (m.mesh.material as THREE.MeshBasicMaterial).opacity = Math.min(1, 1.6 * (1 - t));
      if (m.follow) {
        const p = m.follow();
        if (p) m.mesh.position.set(p.x, 0.06, p.y);
      }
    }
    for (let i = this.texts.length - 1; i >= 0; i--) {
      const f = this.texts[i];
      const t = Math.max(0, now - f.born) / f.life;
      if (t >= 1) {
        f.el.remove();
        this.texts.splice(i, 1);
        continue;
      }
      const s = rig.toScreen(f.x, f.h + f.rise * t, f.y, width, height);
      if (f.el.classList.contains("gold")) {
        const box = numberBounds(s.x, s.y, 40, 12);
        if (receipts.some(r => box.left < r.right && box.right > r.left && box.top < r.bottom && box.bottom > r.top)) {
          const spot = placeNumber(s.x, s.y, -1, 40, receipts, width, height);
          if (spot) { s.x = spot.x; s.y = spot.y; }
        }
      }
      f.el.style.transform = `translate(${s.x.toFixed(1)}px, ${s.y.toFixed(1)}px) translate(-50%, -50%) scale(${(1 + 0.25 * Math.max(0, 0.15 - t) * 6).toFixed(3)})`;
      f.el.style.opacity = String(Math.min(1, 2.5 * (1 - t)));
    }
  }

  dispose(): void {
    for (const m of this.markers) {
      this.scene.remove(m.mesh);
      (m.mesh.material as THREE.Material).dispose();
    }
    for (const c of this.circles.values()) this.scene.remove(c);
    for (const f of this.texts) f.el.remove();
    this.markers.length = 0;
    this.texts.length = 0;
  }
}

export { GOLD, TOWER_RANGE };
