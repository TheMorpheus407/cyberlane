// Crowd control and displacement (cc.*). Control lands on Operatives, Drones and neutrals; structures are immune.
// Besides its own value every control effect has a `lock`: how completely it keeps its target from dodging.
// The price function uses that to raise the value of dodgeable deliveries elsewhere in the build.
import { controllable, liveUnit, ownerOf, ticksOf, unitVector } from "../api.ts";
import { push } from "../move.ts";
import { addStatus, ccTicks, hardControlTicks } from "../status.ts";
import type { BlockSpec, CNode } from "../types.ts";
import { appliedSeconds, holdTicks, lockShare, metres, seconds } from "./common.ts";

export const ccSlow: BlockSpec = {
  id: "cc.slow",
  axis: "cc",
  tier: 1,
  category: "effect",
  status: "done",
  hostile: true,
  sustainable: true,
  summary: "Movement speed reduction by a share, for a duration.",
  note: "Several slows do not add up: the strongest one applies.",
  params: {
    pct: { kind: "number", min: 0.05, max: 0.9, unit: "share", doc: "Share of movement speed taken away." },
    seconds: seconds(0.1, 10, "Duration."),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "slow", { value: n.p.pct as number, ticks: ccTicks(t, holdTicks(rt, c, n.p.seconds as number)) });
  },
  value(pr, n, env) {
    if (pr.holding && env.self) {
      // A lasting slow on oneself is speed given up: it lowers the standing stats.
      pr.standing("moveSpeedPct", -(n.p.pct as number));
      return 0;
    }
    return pr.k("slowPerSecond") * (n.p.pct as number) * appliedSeconds(pr, n.p.seconds as number, env);
  },
  lock(pr, n, env) {
    return pr.k("slowLock") * (n.p.pct as number) * lockShare(pr, env,n.p.seconds as number);
  },
  hold(pr, n, env) {
    return pr.k("slowHold") * (n.p.pct as number) * appliedSeconds(pr, n.p.seconds as number, env);
  },
};

function stunSeconds(n: CNode, dist: number): number {
  return Math.min(n.p.maxSeconds as number, (n.p.seconds as number) + (n.p.perMetre as number) * dist);
}

export const ccStun: BlockSpec = {
  id: "cc.stun",
  axis: "cc",
  tier: 1,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "No movement, no attacks, no casts. Interrupts wind-ups and channels.",
  note: "`perMetre` lengthens the stun with the distance the delivering shot travelled, up to `maxSeconds` (the long-range arrow of the survey).",
  params: {
    seconds: seconds(0.1, 5, "Duration."),
    perMetre: { kind: "number", min: 0, max: 0.5, def: 0, unit: "s/m", doc: "Extra duration per metre the shot travelled." },
    maxSeconds: seconds(0.1, 6, "Upper limit of the duration.", 5),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "stun", { value: 1, ticks: hardControlTicks(rt, x, n, t, ccTicks(t, ticksOf(rt, stunSeconds(n, c.dist)))) });
  },
  value(pr, n, env) {
    return pr.k("stunPerSecond") * appliedSeconds(pr, stunSeconds(n, pr.k("refTravel")), env);
  },
  lock(pr, n, env) {
    return lockShare(pr, env,stunSeconds(n, pr.k("refTravel")));
  },
  hold(pr, n, env) {
    return appliedSeconds(pr, stunSeconds(n, pr.k("refTravel")), env);
  },
};

export const ccRoot: BlockSpec = {
  id: "cc.root",
  axis: "cc",
  tier: 1,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "No movement; the unit may still attack and cast.",
  note: "A rooted Operative cannot cast Programs that dash or leap at cast time; a blink still works.",
  params: { seconds: seconds(0.1, 6, "Duration.") },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "root", { value: 1, ticks: ccTicks(t, ticksOf(rt, n.p.seconds as number)) });
  },
  value(pr, n, env) {
    return pr.k("rootPerSecond") * appliedSeconds(pr, n.p.seconds as number, env);
  },
  lock(pr, n, env) {
    return pr.k("rootLock") * lockShare(pr, env,n.p.seconds as number);
  },
  hold(pr, n, env) {
    return pr.k("rootHold") * appliedSeconds(pr, n.p.seconds as number, env);
  },
};

export const ccAirborne: BlockSpec = {
  id: "cc.airborne",
  axis: "cc",
  tier: 1,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "Knock-up: like a stun, as its own class so that later cleanses can be told to leave it alone.",
  params: { seconds: seconds(0.1, 2.5, "Duration.") },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "airborne", { value: 1, ticks: hardControlTicks(rt, x, n, t, ticksOf(rt, n.p.seconds as number)) });
  },
  value(pr, n, env) {
    return pr.k("airbornePerSecond") * appliedSeconds(pr, n.p.seconds as number, env);
  },
  lock(pr, n, env) {
    return lockShare(pr, env,n.p.seconds as number);
  },
  hold(pr, n, env) {
    return appliedSeconds(pr, n.p.seconds as number, env);
  },
};

export const ccSilence: BlockSpec = {
  id: "cc.silence",
  axis: "cc",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "No Program casts for a duration. The unit still walks and attacks; its Daemons keep working.",
  note: "A cast is refused with the reason `silenced`; a toggle that is on can still be switched off. A wind-up or channel already under way is not interrupted. Inside del.self it is a chosen drawback: the owner casts nothing else for the duration, and the price falls by what that keeps the build's other Programs from doing (nothing, if there are none).",
  params: { seconds: seconds(0.5, 15, "Duration.") },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "silence", { value: 1, ticks: ccTicks(t, ticksOf(rt, n.p.seconds as number)) });
  },
  value(pr, n, env) {
    return pr.k("silencePerSecond") * appliedSeconds(pr, n.p.seconds as number, env);
  },
  silences(n) {
    return n.p.seconds as number;
  },
};

export const ccKnockback: BlockSpec = {
  id: "cc.knockback",
  axis: "cc",
  tier: 1,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "Pushes the unit away from where the delivery came from. It cannot act while it is being moved.",
  note: "Walls stop the push. Interrupts wind-ups and channels. A unit in the middle of a leap is not pushed.",
  params: {
    distance: metres(0.5, 12, "Distance pushed."),
    speed: { kind: "number", min: 5, max: 60, def: 20, unit: "m/s", doc: "Speed of the push." },
  },
  slots: {},
  resolve(rt, n, c) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const [ux, uy] = unitVector(c.sx, c.sy, t.x, t.y, c.dx, c.dy);
    push(rt, t, ux, uy, n.p.distance as number, n.p.speed as number);
  },
  value(pr, n) {
    const d = n.p.distance as number;
    return pr.k("knockbackPerMetre") * d + (pr.k("stunPerSecond") * d) / (n.p.speed as number);
  },
  lock(pr) {
    return pr.k("knockbackLock");
  },
  hold(_pr, n) {
    return (n.p.distance as number) / (n.p.speed as number);
  },
};

export const ccPull: BlockSpec = {
  id: "cc.pull",
  axis: "cc",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "Pulls the unit toward the owner or toward where the delivery came from (a hook, a vortex).",
  note: "Stops `gap` metres in front of the destination and at walls. The unit cannot act while it is being moved.",
  params: {
    to: { kind: "enum", values: ["caster", "origin"], def: "caster", doc: "Pull toward the owner's position now, or toward the place the delivery came from." },
    distance: metres(0.5, 30, "Largest distance pulled."),
    gap: metres(0, 5, "Distance from the destination at which the pull ends.", 1),
    speed: { kind: "number", min: 5, max: 80, def: 30, unit: "m/s", doc: "Speed of the pull." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const o = ownerOf(rt, x);
    const tx = n.p.to === "caster" ? o.x : c.sx;
    const ty = n.p.to === "caster" ? o.y : c.sy;
    const dx = tx - t.x;
    const dy = ty - t.y;
    const d = Math.sqrt(dx * dx + dy * dy);
    const move = Math.min(n.p.distance as number, d - (n.p.gap as number));
    if (move <= 0 || d < 1e-6) return;
    push(rt, t, dx / d, dy / d, move, n.p.speed as number);
  },
  value(pr, n) {
    const d = Math.max(0.5, Math.min(n.p.distance as number, pr.k("refRange")) - 0.5 * (n.p.gap as number));
    return pr.k("pullPerMetre") * d + (pr.k("stunPerSecond") * d) / (n.p.speed as number);
  },
  lock(pr) {
    return pr.k("pullLock");
  },
  hold(pr, n) {
    const d = Math.max(0.5, Math.min(n.p.distance as number, pr.k("refRange")) - 0.5 * (n.p.gap as number));
    return d / (n.p.speed as number);
  },
};
