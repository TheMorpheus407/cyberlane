// Tether (cc.tether): links target to the caster or origin point; if not broken by distance within `seconds`, triggers `onHold`.
import { getEntity } from "../../world/entity.ts";
import { controllable, hitCtx, liveUnit, run, ticksOf } from "../api.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { blankCtx } from "../types.ts";
import { metres, scale, seconds, unitSlot } from "./common.ts";

export const ccTether: BlockSpec = {
  id: "cc.tether",
  axis: "cc",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "Links the target to the caster or cast origin; if it fails to break `breakRange` before `seconds` elapses, `onHold` fires.",
  note: "Checks tether distance every tick; walking or dashing outside `breakRange` (or killing the caster when anchored to `caster`) snaps the link harmlessly. Counterplay: sprint, dash or blink past `breakRange` before the timer completes, or cleanse the tether.",
  params: {
    to: { kind: "enum", values: ["caster", "origin"], def: "caster", doc: "Anchor the link to the caster's live position or to where the hit originated." },
    seconds: seconds(0.5, 5, "Time the tether must hold before `onHold` resolves.", 1.5),
    breakRange: metres(2, 16, "Distance beyond which the tether snaps without firing `onHold`.", 6),
  },
  slots: {
    onHold: unitSlot("effects that resolve on the target if the tether holds for the full duration", true),
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const ticks = ticksOf(rt, n.p.seconds as number);
    addStatus(rt, x, n, t, "tether", {
      value: n.p.breakRange as number,
      ticks,
      interval: 1,
      c,
      ax: c.sx,
      ay: c.sy,
      anchorId: x.ownerId,
    });
  },
  pulse(rt, n, s, t) {
    let ax = s.ax ?? t.x;
    let ay = s.ay ?? t.y;
    if (n.p.to === "caster") {
      const o = getEntity(rt.world, s.anchorId ?? s.exec.ownerId);
      if (!o || !o.alive || o.removed) {
        s.until = rt.world.tick;
        return;
      }
      ax = o.x;
      ay = o.y;
    }
    const dx = t.x - ax;
    const dy = t.y - ay;
    const br = n.p.breakRange as number;
    if (dx * dx + dy * dy > br * br) {
      // Target escaped beyond breakRange: tether snaps without firing onHold.
      s.until = rt.world.tick;
      return;
    }
    if (rt.world.tick >= s.until) {
      const base = blankCtx(ax, ay);
      base.dist = s.dist;
      base.stacks = s.stacks;
      base.mul = s.mul;
      run(rt, s.exec, n, "onHold", hitCtx(base, t));
    }
  },
  price(pr, n, env) {
    const secs = n.p.seconds as number;
    const br = n.p.breakRange as number;
    // Escape chance scales with how quickly reference moveSpeed can cover half of breakRange.
    const walkOut = br / Math.max(1, pr.k("refTargetSpeed"));
    const holdProb = Math.max(0.2, Math.min(0.95, walkOut / (walkOut + secs * pr.k("tetherEscapeSlope"))));
    const followBonus = n.p.to === "caster" ? 1.15 : 1;
    const w = Math.min(1, holdProb * followBonus);
    return pr.slot(n, "onHold", scale(env, w));
  },
};
