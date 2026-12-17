// Drawing what objectives.ts reads from the view.
// - Pickups: the kit's three tokens (they hover and turn, cool white, told apart by their shape), a ring on the
//   ground that empties until the pickup is gone (dashed for a buff a holder dropped), and a label with the buff
//   and the time it would give.
// - Camps: a thin cool-white ring on the pad, bright while the camp stands, dim while it is cleared or not there
//   yet, filling towards its return when the team knows when that is.
// - The Relay: the capture circle in its holder's colour (cool white while nobody holds it, dashed while it is
//   locked), a ring filling in the capturing team's colour while the team sees a capture, and a label over the mast
//   (opens in, locked for, capture progress). The mast itself is a unit (units.ts) in its holder's colour.
// - The Wrecker: its leash around the pit while it stands, a line to what it attacks while the team sees it, and
//   when the pit is empty a ring filling towards its return with a countdown; the mech gets a ring in its team's
//   colour under it.
// Every number comes from the view or from published numbers; nothing is drawn that the team does not know.
import * as THREE from "three";
import { fieldInk } from "./field/ink.ts";
import type { TeamName } from "@cyberlane/protocol";
import { CSS_TEAM, TEAM_COLOR, TOWER_RANGE } from "./colors.ts";
import type { CampState, ObjectiveRules, WorldState } from "./objectives.ts";
import { clockOf } from "./objectives.ts";
import { buffSvg } from "./statusMarks.ts";
import type { KitTemplate } from "./worldView.ts";
import { createKitMaterial } from "./worldShaders.ts";

const NEUTRAL = new THREE.Color(0xdcefff);
const NEUTRAL_CSS = "#dcefff";

const BUFF_COLOR: Record<string, { hex: number; css: string }> = {
  BITE: { hex: 0xff5a26, css: "#ff7340" },
  ESCORT: { hex: 0x22e3ff, css: "#4beaff" },
  OVERCLOCK: { hex: 0x4d94ff, css: "#6eabff" },
};

function buffAccent(buff: string): { hex: number; css: string } {
  return BUFF_COLOR[buff] ?? { hex: 0xdcefff, css: NEUTRAL_CSS };
}

interface Token {
  root: THREE.Group;
  model: THREE.Object3D;
  mixer: THREE.AnimationMixer | null;
  age: number;
  phase: number;
  seen: number;
}

const ringVert = /* glsl */ `
  varying vec2 vP;
  void main() { vP = position.xz; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }
`;
// A ring that fills clockwise from north (12 o'clock on the screen), like a clock: `fill` of it at `fillAlpha`, the
// rest at `strength`; `dash` > 0 cuts it into that many dashes.
const ringFrag = /* glsl */ `
  uniform vec3 color;
  uniform float strength;
  uniform float fill;
  uniform float fillAlpha;
  uniform float dash;
  varying vec2 vP;
  void main() {
    float a = fract(atan(vP.x, -vP.y) / 6.2831853 + 1.0);
    if (dash > 0.0 && fract(a * dash) > 0.55) discard;
    float on = a <= fill ? 1.0 : 0.0;
    float o = mix(strength, fillAlpha, on * step(0.001, fill));
    if (o <= 0.001) discard;
    gl_FragColor = vec4(color, o);
    #include <colorspace_fragment>
  }
`;

type RingMesh = THREE.Mesh<THREE.RingGeometry, THREE.ShaderMaterial>;

const campOctVert = /* glsl */ `
  varying vec2 vP;
  void main() { vP = position.xz; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }
`;
// Layered octagonal holographic camp zone (matching target_camp.jpg): outer crisp cyan/cool-white octagon,
// warm amber corner brackets while active, and clockwise progress fill while respawning.
const campOctFrag = /* glsl */ `
  uniform vec3 color;
  uniform float strength;
  uniform float fill;
  uniform float fillAlpha;
  uniform float dash;
  varying vec2 vP;
  float sdOctagon(vec2 p, float r) {
    const vec3 k = vec3(-0.9238795325, 0.3826834323, 0.4142135623);
    p = abs(p);
    p -= 2.0 * min(dot(vec2( k.x, k.y), p), 0.0) * vec2( k.x, k.y);
    p -= 2.0 * min(dot(vec2(-k.x, k.y), p), 0.0) * vec2(-k.x, k.y);
    p -= vec2(clamp(p.x, -k.z * r, k.z * r), r);
    return length(p) * sign(p.y);
  }
  void main() {
    float dOuter = sdOctagon(vP, 3.12);
    float dInner = sdOctagon(vP, 2.82);
    float px = max(fwidth(dOuter), 0.016);
    float outerBand = 1.0 - smoothstep(0.040 - px, 0.040 + px, abs(dOuter));
    float innerBand = 1.0 - smoothstep(0.020 - px, 0.020 + px, abs(dInner));
    float halo = exp(-abs(dOuter) * 5.2) * 0.16;
    float a = fract(atan(vP.x, -vP.y) / 6.2831853 + 1.0);
    float on = a <= fill ? 1.0 : 0.0;
    float campUp = smoothstep(0.16, 0.28, strength);
    // Warm amber holographic accent on the 4 cardinal/diagonal facets while the camp is up.
    float ang = atan(vP.y, vP.x);
    float facetWarm = smoothstep(0.42, 0.88, abs(cos(ang * 2.0))) * campUp;
    vec3 rimCol = mix(vec3(0.32, 0.72, 1.0), vec3(1.0, 0.68, 0.24), facetWarm * 0.85);
    vec3 col = mix(color, rimCol, 0.78);
    float baseO = mix(strength, fillAlpha, on * step(0.001, fill));
    float o = clamp((outerBand * 0.95 + halo + innerBand * 0.42) * max(baseO * 1.55, 0.07), 0.0, 0.74);
    if (dOuter > 0.42 || (dInner < -0.22 && outerBand < 0.01) || o <= 0.012) discard;
    gl_FragColor = vec4(col, o);
    #include <colorspace_fragment>
  }
`;

function makeCampOctagon(): RingMesh {
  const m = new THREE.Mesh(
    new THREE.PlaneGeometry(7.6, 7.6).rotateX(-Math.PI / 2) as unknown as THREE.RingGeometry,
    new THREE.ShaderMaterial({
      uniforms: { color: { value: NEUTRAL.clone() }, strength: { value: 0.5 }, fill: { value: 0 }, fillAlpha: { value: 0.5 }, dash: { value: 0 } },
      vertexShader: campOctVert,
      fragmentShader: campOctFrag,
      transparent: true,
      depthWrite: false,
    }),
  );
  m.renderOrder = 1;
  return m;
}

function makeRing(inner: number, outer: number, segments = 72): RingMesh {
  const m = new THREE.Mesh(
    new THREE.RingGeometry(inner, outer, segments).rotateX(-Math.PI / 2),
    new THREE.ShaderMaterial({
      uniforms: { color: { value: NEUTRAL.clone() }, strength: { value: 0.5 }, fill: { value: 0 }, fillAlpha: { value: 0.5 }, dash: { value: 0 } },
      vertexShader: ringVert,
      fragmentShader: ringFrag,
      transparent: true,
      depthWrite: false,
    }),
  );
  m.renderOrder = 1;
  return m;
}

function setRing(r: RingMesh, color: THREE.Color | number, strength: number, fill = 0, fillAlpha = 0.5, dash = 0): void {
  const u = r.material.uniforms;
  if (typeof color === "number") (u.color.value as THREE.Color).setHex(color);
  else (u.color.value as THREE.Color).copy(color);
  u.strength.value = strength;
  u.fill.value = fill;
  u.fillAlpha.value = fillAlpha;
  u.dash.value = dash;
}

// ---------------------------------------------------------------------------------------------------------------
// Labels: a small pooled DOM layer over the canvas (textContent only).

const LABEL_STYLE_ID = "cyberlane-objective-labels";
const LABEL_CSS = `
.ol-layer { position: absolute; inset: 0; pointer-events: none; overflow: hidden; }
.ol-label { position: absolute; left: 0; top: 0; display: flex; align-items: center; gap: 4px; white-space: nowrap;
  font: 700 calc(11px * var(--ws, 1))/1.1 var(--font, system-ui, sans-serif); letter-spacing: 0.1em; color: ${NEUTRAL_CSS};
  padding: calc(3px * var(--ws, 1)) calc(8px * var(--ws, 1)) calc(3px * var(--ws, 1)) calc(6px * var(--ws, 1));
  background: #0b1020; border: 1px solid currentColor; border-left-width: calc(3px * var(--ws, 1));
  clip-path: polygon(0 0, calc(100% - 6px) 0, 100% 6px, 100% 100%, 0 100%); will-change: transform; }
.ol-label > span:not(.ol-icon):not(.ol-name) { color: #eef1fb; letter-spacing: 0.04em; }
.ol-label svg { width: calc(13px * var(--ws, 1)); height: calc(13px * var(--ws, 1)); display: block; }
.ol-label .ol-time { font-weight: 700; font-variant-numeric: tabular-nums; }
.ol-label .ol-sub { font-weight: 600; font-size: 0.88em; opacity: 0.8; font-variant-numeric: tabular-nums; }
.ol-label .ol-tag { font-size: 0.8em; padding: 1px 4px; background: rgba(220, 239, 255, 0.18); }
.ol-label .ol-tag:empty, .ol-label .ol-sub:empty, .ol-label .ol-time:empty { display: none; }
.ol-label.ol-dropped { border-style: dashed; }
.ol-label.ol-big { font-size: calc(13px * var(--ws, 1)); }
`;

interface Label {
  el: HTMLDivElement;
  icon: HTMLSpanElement;
  name: HTMLSpanElement;
  time: HTMLSpanElement;
  sub: HTMLSpanElement;
  tag: HTMLSpanElement;
  iconKey: string;
  seen: number;
}

export interface LabelSpec {
  /** Buff glyph, or "". */
  icon: string;
  name: string;
  time: string;
  sub: string;
  tag: string;
  color: string;
  cls: string;
}

class Labels {
  private readonly root: HTMLDivElement;
  private readonly pool = new Map<string, Label>();
  private stamp = 0;

  constructor(overlay: HTMLElement) {
    const doc = overlay.ownerDocument;
    if (!doc.getElementById(LABEL_STYLE_ID)) {
      const style = doc.createElement("style");
      style.id = LABEL_STYLE_ID;
      style.textContent = LABEL_CSS;
      doc.head.appendChild(style);
    }
    this.root = doc.createElement("div");
    this.root.className = "ol-layer";
    overlay.appendChild(this.root);
  }

  begin(): void {
    this.stamp++;
  }

  show(key: string, x: number, y: number, spec: LabelSpec): void {
    let l = this.pool.get(key);
    if (!l) {
      const doc = this.root.ownerDocument;
      const el = doc.createElement("div");
      const span = (cls: string): HTMLSpanElement => {
        const s = doc.createElement("span");
        s.className = cls;
        el.appendChild(s);
        return s;
      };
      const icon = span("ol-icon");
      const name = span("ol-name");
      const time = span("ol-time");
      const sub = span("ol-sub");
      const tag = span("ol-tag");
      this.root.appendChild(el);
      l = { el, icon, name, time, sub, tag, iconKey: "", seen: 0 };
      this.pool.set(key, l);
    }
    l.seen = this.stamp;
    const cls = `ol-label ${spec.cls}`;
    if (l.el.className !== cls) l.el.className = cls;
    if (l.el.style.color !== spec.color) l.el.style.color = spec.color;
    if (l.iconKey !== spec.icon) {
      l.iconKey = spec.icon;
      const svg = spec.icon ? buffSvg(l.el.ownerDocument, spec.icon) : null;
      l.icon.replaceChildren(...(svg ? [svg] : []));
      l.icon.style.display = svg ? "" : "none";
    }
    for (const [span, text] of [
      [l.name, spec.name],
      [l.time, spec.time],
      [l.sub, spec.sub],
      [l.tag, spec.tag],
    ] as const) {
      if (span.textContent !== text) span.textContent = text;
      span.style.display = text ? "" : "none";
    }
    l.el.style.display = "";
    l.el.style.transform = `translate(${x.toFixed(0)}px, ${y.toFixed(0)}px) translate(-50%, -100%)`;
  }

  end(): void {
    for (const [k, l] of this.pool) {
      if (l.seen === this.stamp) continue;
      l.el.remove();
      this.pool.delete(k);
    }
  }

  /** The labels shown now (smoke report): key -> text. */
  texts(): Record<string, string> {
    const out: Record<string, string> = {};
    for (const [k, l] of this.pool) out[k] = [l.name.textContent, l.time.textContent, l.sub.textContent, l.tag.textContent].filter((t) => t).join(" ");
    return out;
  }

  dispose(): void {
    this.root.remove();
    this.pool.clear();
  }
}

// ---------------------------------------------------------------------------------------------------------------

/** What one frame of the layer needs from the game. */
export interface ObjectiveFrame {
  state: WorldState;
  /** Drawn position of a unit this frame, or null. */
  pos(id: number): { x: number; y: number } | null;
  /** Frame time, seconds. */
  seconds: number;
  /** The render tick (labels count down from the view's numbers at this time). */
  tick: number;
  rules: ObjectiveRules;
  myTeam: TeamName;
  selfId: number;
  /** Screen position (CSS pixels) of a world point at height `h`. */
  screen(x: number, h: number, y: number): { x: number; y: number; visible: boolean };
  /** The kit's tokens are drawn (the world is on); otherwise the units layer draws placeholder pickups. */
  tokens: boolean;
}

function teamColor(t: TeamName | null): number {
  return t ? TEAM_COLOR[t] : 0xdcefff;
}

function teamCss(t: TeamName | null): string {
  return t ? CSS_TEAM[t] : NEUTRAL_CSS;
}

export class ObjectiveLayer {
  private readonly scene: THREE.Group;
  /** Everything this layer draws in 3D (the tokens are hidden while the graybox is shown). */
  readonly root = new THREE.Group();
  private readonly pickups = new Map<number, Token>();
  private readonly pickupRings = new Map<number, RingMesh>();
  private readonly rings = new Map<string, RingMesh>();
  private readonly mats = new Map<string, THREE.ShaderMaterial[]>();
  private readonly token: (buff: string) => KitTemplate | null;
  private readonly labels: Labels | null;
  private stamp = 0;
  // The Relay
  private relayCircle: RingMesh | null = null;
  private relayProgress: RingMesh | null = null;
  // The Wrecker
  private leash: RingMesh | null = null;
  private pitReturn: RingMesh | null = null;
  private readonly ink = fieldInk();
  private readonly mechRings = new Map<number, RingMesh>();
  /** What the last frame drew, for the smoke report. */
  readonly drawn = { pickups: 0, dropped: 0, relay: "", wrecker: "", mechs: 0, labels: {} as Record<string, string> };

  constructor(scene: THREE.Scene, token: (buff: string) => KitTemplate | null, overlay: HTMLElement | null = null) {
    scene.add(this.root);
    this.scene = this.root;
    this.token = token;
    this.labels = overlay ? new Labels(overlay) : null;
  }

  /** True once the token of this buff can be drawn (the placeholder pickup stays until then). */
  canDraw(buff: string): boolean {
    return this.token(buff) !== null;
  }

  private materials(tpl: KitTemplate, buff: string): THREE.ShaderMaterial[] {
    const key = `${tpl.name}:${buff}`;
    let list = this.mats.get(key);
    if (!list) {
      const glow = new THREE.Color(buffAccent(buff).hex);
      list = tpl.meshes.map((m) => createKitMaterial({ base: m.base, clip: "none", led: m.led ? { map: m.led, color: glow } : null }));
      this.mats.set(key, list);
    }
    return list;
  }

  private make(buff: string, scale: number, seed = 0): Token | null {
    const tpl = this.token(buff);
    if (!tpl) return null;
    const model = tpl.gltf.scene.clone(true);
    const mats = this.materials(tpl, buff);
    const surfaces: THREE.Mesh[] = [];
    model.traverse((o) => {
      const m = o as THREE.Mesh;
      if (!m.isMesh) return;
      m.material = mats[surfaces.length % mats.length];
      surfaces.push(m);
    });
    for (const mesh of surfaces) mesh.add(new THREE.Mesh(mesh.geometry, this.ink));
    const root = new THREE.Group();
    root.add(model);
    root.scale.setScalar(scale);
    let mixer: THREE.AnimationMixer | null = null;
    const idle = tpl.gltf.animations.find((c) => c.name === "idle") ?? tpl.gltf.animations[0];
    if (idle) {
      mixer = new THREE.AnimationMixer(model);
      mixer.clipAction(idle).play();
    }
    this.scene.add(root);
    return { root, model, mixer, age: 0, phase: (seed * 1.73) % (Math.PI * 2), seen: 0 };
  }

  private ring(c: CampState): RingMesh {
    let r = this.rings.get(c.id);
    if (!r) {
      r = makeCampOctagon();
      r.position.set(c.x, 0.03, c.y);
      this.scene.add(r);
      this.rings.set(c.id, r);
    }
    return r;
  }

  private placed(make: () => RingMesh, x: number, y: number, lift = 0.04): RingMesh {
    const r = make();
    r.position.set(x, lift, y);
    this.scene.add(r);
    return r;
  }

  /** One frame. */
  update(f: ObjectiveFrame): void {
    this.stamp++;
    const { state, rules } = f;
    const labels = this.labels;
    labels?.begin();
    const rate = rules.tickRate;
    const ahead = Math.max(0, f.tick - state.tick);

    // Pickups: token, ring and label.
    let dropped = 0;
    for (const p of state.pickups) {
      let t = this.pickups.get(p.id);
      if (t && !f.tokens) {
        // The graybox: the units layer draws its placeholder instead.
        this.dropToken(this.pickups, p.id, t);
        t = undefined;
      }
      if (!t && f.tokens) {
        const made = this.make(p.buff, 1, p.id);
        if (made) {
          t = made;
          this.pickups.set(p.id, t);
        }
      }
      if (t) {
        t.seen = this.stamp;
        t.age += Math.max(0, Math.min(0.1, f.seconds));
        const u = Math.min(1, t.age / 0.28);
        const deploy = 1 + 2.35 * (u - 1) ** 3 + 1.35 * (u - 1) ** 2;
        const s = Math.max(0.12, deploy);
        t.root.scale.setScalar(s);
        t.root.position.set(p.x, 0.22 * u + Math.sin(t.age * 2.7 + t.phase) * 0.085 * u, p.y);
        t.model.rotation.y = t.age * 1.15 + t.phase;
        t.mixer?.update(f.seconds);
      }
      const accent = buffAccent(p.buff);
      let r = this.pickupRings.get(p.id);
      if (!r) {
        r = this.placed(() => makeRing(0.84, 0.95, 48), p.x, p.y, 0.035);
        this.pickupRings.set(p.id, r);
      }
      r.position.set(p.x, 0.035, p.y);
      r.userData.seen = this.stamp;
      const left = Math.max(0, p.expiresIn - ahead);
      const share = rules.pickupTicks ? Math.min(1, left / rules.pickupTicks) : p.left;
      setRing(r, accent.hex, 0.12, Math.max(0.001, share), 0.72, p.dropped ? 18 : 0);
      if (p.dropped) dropped++;
      if (labels) {
        const s = f.screen(p.x, 1.72, p.y);
        const leftSec = Math.ceil(left / rate);
        if (s.visible) {
          labels.show(`pickup:${p.id}`, s.x, s.y, {
            icon: p.buff,
            name: p.buff,
            time: clockOf(Math.max(0, p.gives - (p.dropped ? ahead : 0)), rate),
            sub: leftSec <= 15 ? `${leftSec}s` : "",
            tag: p.dropped ? "DROPPED" : "",
            color: accent.css,
            cls: p.dropped ? "ol-dropped" : "",
          });
        }
      }
    }
    for (const [id, t] of this.pickups) if (t.seen !== this.stamp) this.dropToken(this.pickups, id, t);
    for (const [id, r] of this.pickupRings) if (r.userData.seen !== this.stamp) this.dropRing(this.pickupRings, id, r);

    // Camps.
    for (const c of state.camps) {
      const r = this.ring(c);
      const standing = c.phase === "up" || c.phase === "fighting";
      const back = (rules.respawnByType?.[c.type] ?? rules.respawnTicks) || 1;
      const fill = !standing && c.respawnTick !== null ? Math.max(0.001, Math.min(1, 1 - (c.respawnTick - f.tick) / back)) : 0;
      setRing(r, NEUTRAL, standing ? 0.3 : c.phase === "unknown" ? 0.14 : 0.07, fill, 0.5);
    }

    // The Relay.
    const relay = state.relay;
    if (relay) {
      if (!this.relayCircle) this.relayCircle = this.placed(() => makeRing(relay.captureRadius - 0.13, relay.captureRadius, 120), relay.x, relay.y, 0.05);
      if (!this.relayProgress) this.relayProgress = this.placed(() => makeRing(relay.captureRadius - 0.62, relay.captureRadius - 0.2, 120), relay.x, relay.y, 0.06);
      const locked = relay.lockedUntil !== null && relay.lockedUntil > f.tick;
      const color = teamColor(relay.owner);
      setRing(this.relayCircle, color, !relay.up ? 0.14 : relay.owner ? 0.6 : 0.42, 0, 0.5, locked ? 60 : 0);
      this.relayProgress.visible = relay.capturing !== null && relay.progress !== null;
      if (relay.capturing !== null && relay.progress !== null) setRing(this.relayProgress, teamColor(relay.capturing), 0.1, Math.max(0.001, relay.progress), 0.9);
      let text = "";
      let time = "";
      let sub = "";
      let css = teamCss(relay.owner);
      if (!relay.up) {
        text = "RELAY";
        sub = relay.opensAt !== null ? `opens ${clockOf(relay.opensAt - f.tick, rate)}` : "closed";
      } else if (relay.capturing !== null && relay.progress !== null) {
        text = relay.capturing === f.myTeam ? "CAPTURING" : "ENEMY CAPTURING";
        time = `${Math.round(relay.progress * 100)}%`;
        css = teamCss(relay.capturing);
      } else if (locked && relay.lockedUntil !== null) {
        text = "RELAY";
        time = `locked ${clockOf(relay.lockedUntil - f.tick, rate)}`;
      } else {
        text = "RELAY";
        sub = relay.owner === null ? "open" : relay.owner === f.myTeam ? "yours" : "enemy";
      }
      this.drawn.relay = `${relay.owner ?? "N"}${locked ? " locked" : ""}${relay.capturing ? ` capturing ${relay.capturing} ${Math.round((relay.progress ?? 0) * 100)}%` : ""}${relay.up ? "" : " closed"}`;
      if (labels) {
        const s = f.screen(relay.x, 6.4, relay.y);
        if (s.visible) labels.show("relay", s.x, s.y, { icon: "", name: text, time, sub, tag: "", color: css, cls: "ol-big" });
      }
    }

    // The Wrecker.
    const w = state.wrecker;
    if (w) {
      if (!this.leash) this.leash = this.placed(() => makeRing(w.leash - 0.1, w.leash, 160), w.x, w.y, 0.05);
      if (!this.pitReturn) this.pitReturn = this.placed(() => makeRing(3.0, 3.3, 96), w.x, w.y, 0.05);
      const fighting = w.seen !== null && w.seen.targetId !== null;
      this.leash.visible = w.up;
      if (w.up) setRing(this.leash, fighting ? TOWER_RANGE : NEUTRAL, fighting ? 0.45 : 0.16, 0, 0.5, 90);
      this.pitReturn.visible = !w.up && w.respawnTick !== null;
      if (!w.up && w.respawnTick !== null) {
        const period = rules.wreckerRespawnTicks ?? 1;
        setRing(this.pitReturn, NEUTRAL, 0.035, Math.max(0.001, Math.min(1, 1 - (w.respawnTick - f.tick) / period)), 0.65);
      }
      this.drawn.wrecker = w.up ? (w.seen ? `up, seen, ${Math.round(w.seen.integrity)}/${Math.round(w.seen.maxIntegrity)}${fighting ? ", fighting" : ""}` : "up, not seen") : `empty, back in ${w.respawnTick !== null ? clockOf(w.respawnTick - f.tick, rate) : "?"}`;
      if (labels && !w.up && w.respawnTick !== null) {
        const period = rules.wreckerRespawnTicks ?? 1;
        const sinceDown = Math.max(0, (period - (w.respawnTick - f.tick)) / rate);
        // Lift label clear of the collapsing Wrecker during the first ~2.1s, then settle cleanly over the open pit floor.
        const settle = Math.max(0, Math.min(1, (sinceDown - 0.9) / 1.2));
        const labelH = 3.85 - 2.65 * settle * settle * (3 - 2 * settle);
        const s = f.screen(w.x, labelH, w.y);
        if (s.visible) {
          const taken = w.lastTakenBy !== null;
          labels.show("pit", s.x, s.y, { icon: "", name: "WRECKER", time: clockOf(w.respawnTick - f.tick, rate), sub: taken ? `taken by ${w.lastTakenBy === f.myTeam ? "you" : "enemy"}` : "", tag: "", color: NEUTRAL_CSS, cls: "ol-big" });
        }
      }
    }

    // Mechs: a ring in the team's colour.
    for (const m of state.mechs) {
      let r = this.mechRings.get(m.id);
      if (!r) {
        r = this.placed(() => makeRing(1.65, 1.95, 64), m.x, m.y, 0.04);
        this.mechRings.set(m.id, r);
      }
      const at = f.pos(m.id) ?? m;
      r.position.set(at.x, 0.04, at.y);
      r.userData.seen = this.stamp;
      setRing(r, teamColor(m.team), 0.85);
    }
    for (const [id, r] of this.mechRings) if (r.userData.seen !== this.stamp) this.dropRing(this.mechRings, id, r);

    labels?.end();
    this.drawn.pickups = state.pickups.length;
    this.drawn.dropped = dropped;
    this.drawn.mechs = state.mechs.length;
    this.drawn.labels = labels ? labels.texts() : {};
  }

  private dropToken<K>(m: Map<K, Token>, k: K, t: Token): void {
    this.scene.remove(t.root);
    t.mixer?.stopAllAction();
    m.delete(k);
  }

  private dropRing<K>(m: Map<K, RingMesh>, k: K, r: RingMesh): void {
    this.scene.remove(r);
    r.geometry.dispose();
    r.material.dispose();
    m.delete(k);
  }

  /** Counts for the smoke report. */
  report(): { pickups: number; dropped: number; relay: string; wrecker: string; mechs: number; labels: Record<string, string> } {
    return { ...this.drawn, labels: { ...this.drawn.labels } };
  }

  dispose(): void {
    for (const [id, t] of this.pickups) this.dropToken(this.pickups, id, t);
    for (const [id, r] of this.pickupRings) this.dropRing(this.pickupRings, id, r);
    for (const [id, r] of this.mechRings) this.dropRing(this.mechRings, id, r);
    for (const r of [...this.rings.values(), this.relayCircle, this.relayProgress, this.leash, this.pitReturn]) {
      if (!r) continue;
      this.scene.remove(r);
      r.geometry.dispose();
      r.material.dispose();
    }
    this.ink.dispose();
    for (const list of this.mats.values()) for (const m of list) m.dispose();
    this.labels?.dispose();
  }
}
