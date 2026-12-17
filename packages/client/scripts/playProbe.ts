// What the own figure does in every drawn frame: the clip its director chose, its drawn ground speed, where it is
// drawn, and how many effect lights are alive. The capture scripts use it to show a clip that lingers after a
// teleport, or a light that outlives its effect, as a timeline instead of a guess from stills.
import type { Tab } from "./cdp.ts";

export interface PlayRow {
  /** Milliseconds on the page's clock. */
  ms: number;
  clip: string;
  x: number;
  y: number;
  /** Drawn ground speed since the previous frame, metres per second. */
  speed: number;
  /** Effect lights with any strength left, and their tags (0: a burst, others: a light held by an effect). */
  lights: number;
  tags: number[];
  /** Her integrity: a light while it drops belongs to a hit she takes. */
  hp: number;
}

export interface ClipRun {
  clip: string;
  /** Milliseconds after the mark the run starts and how long it lasts. */
  at: number;
  ms: number;
  frames: number;
  topSpeed: number;
}

export async function startPlayProbe(tab: Tab): Promise<void> {
  await tab.eval(`(() => {
    const g = window.__cyber.game();
    if (window.__playProbe) { window.__playProbe.rows.length = 0; return; }
    const probe = (window.__playProbe = { rows: [] });
    const draw = g.renderer.render.bind(g.renderer);
    let last = null;
    g.renderer.render = (scene, camera) => {
      const out = draw(scene, camera);
      if (scene !== g.scene) return out;
      const id = g.latest?.self.id;
      const v = g.units.visuals.get(id);
      const d = g.units.figureOf(id)?.director;
      if (!v || !d) return out;
      const now = performance.now();
      // The scene is drawn several times a frame (depth, bloom): one row per frame.
      if (last && now - last.t < 4) return out;
      const speed = last ? Math.hypot(v.x - last.x, v.y - last.y) / Math.max(0.001, (now - last.t) / 1000) : 0;
      last = { x: v.x, y: v.y, t: now };
      const lit = g.sudoFx.lights.slots.filter((s) => s.active);
      probe.rows.push({ ms: Math.round(now), clip: d.chosen, x: +v.x.toFixed(2), y: +v.y.toFixed(2), speed: +speed.toFixed(2), lights: lit.length, tags: lit.map((s) => s.tag), hp: g.latest.self.integrity });
      return out;
    };
  })()`);
}

export function pageNow(tab: Tab): Promise<number> {
  return tab.eval<number>("performance.now()");
}

export function readPlayProbe(tab: Tab, sinceMs: number): Promise<PlayRow[]> {
  return tab.eval<PlayRow[]>(`window.__playProbe.rows.filter((r) => r.ms >= ${sinceMs})`);
}

/** A hit she takes lights her and the road for about this long. */
const HIT_LIGHT_MS = 1500;

export interface Span {
  name: string;
  from: number;
  to: number;
  /** Nothing is cast or hit in this span: no effect light may be alive and no dash clip may play. */
  quiet: boolean;
}

/** What a player would call an artefact, as far as a timeline can show it; times are ms after `markMs`. */
export function findAnomalies(rows: readonly PlayRow[], spans: readonly Span[], markMs: number): string[] {
  const found: string[] = [];
  const runs = clipRuns(rows, markMs);
  for (let i = 1; i + 1 < runs.length; i++) {
    const r = runs[i];
    if (r.ms < 70 && runs[i - 1].clip === runs[i + 1].clip) found.push(`${r.at.toFixed(0)} ms: ${r.clip} for ${r.frames} frame(s) inside ${runs[i - 1].clip}`);
  }
  for (const s of spans) {
    if (!s.quiet) continue;
    const inside = rows.filter((r) => r.ms >= s.from && r.ms <= s.to);
    const hitAt = rows.filter((r, i) => i > 0 && r.hp < rows[i - 1].hp).map((r) => r.ms);
    // Her own attack on a unit that walked up (she acquires targets by herself) lights the road as well.
    const actedAt = rows.filter((r) => r.clip.startsWith("attack_") || r.clip.startsWith("cast_")).map((r) => r.ms);
    const explained = [...hitAt, ...actedAt];
    const lit = inside.filter((r) => r.lights > 0 && !explained.some((t) => r.ms >= t - 100 && r.ms <= t + HIT_LIGHT_MS));
    if (lit.length > 0) found.push(`${(lit[0].ms - markMs).toFixed(0)} ms (${s.name}): ${lit.length} frame(s) with an effect light alive (tags ${[...new Set(lit.flatMap((r) => r.tags))].join(",")})`);
    const dashing = inside.filter((r) => r.clip === "dash");
    if (dashing.length > 0) found.push(`${(dashing[0].ms - markMs).toFixed(0)} ms (${s.name}): ${dashing.length} frame(s) of the dash clip`);
    // The own figure's position advances with the server's ticks, so single frames without a step are normal
    // inside a walk; running in place is a stretch of them.
    let still = 0;
    let longest = 0;
    for (const r of inside) {
      still = r.clip === "run" && r.speed < 0.2 ? still + 1 : 0;
      longest = Math.max(longest, still);
    }
    if (longest > 8) found.push(`(${s.name}): the run clip for ${longest} frames in a row without movement`);
  }
  return found;
}

/** Consecutive frames on the same clip folded into runs, timed from `markMs`. */
export function clipRuns(rows: readonly PlayRow[], markMs: number): ClipRun[] {
  const runs: ClipRun[] = [];
  for (let i = 0; i < rows.length; i++) {
    const r = rows[i];
    const open = runs[runs.length - 1];
    if (open && open.clip === r.clip) {
      open.frames++;
      open.ms = r.ms - markMs - open.at;
      open.topSpeed = Math.max(open.topSpeed, r.speed);
    } else {
      runs.push({ clip: r.clip, at: r.ms - markMs, ms: 0, frames: 1, topSpeed: r.speed });
    }
  }
  return runs;
}
