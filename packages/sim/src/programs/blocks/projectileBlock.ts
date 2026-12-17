// Projectile block (def.projectile_block): deploys a barrier field that destroys incoming enemy projectiles.
import { ownerOf, ticksOf } from "../api.ts";
import { claimSingleSpawn, enforceZoneCap, spawnZone } from "../objects.ts";
import type { BlockSpec } from "../types.ts";
import { childCtx } from "../types.ts";
import { metres, reach, seconds } from "./common.ts";

export const defProjectileBlock: BlockSpec = {
  id: "def.projectile_block",
  axis: "def",
  tier: 2,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Deploys a protective barrier that intercepts and destroys incoming enemy Program projectiles (shots and homing casts). Basic attacks are targeted and pass it.",
  note: "With `follow` on, moves with the owner; with `integrity` > 0, shatters once it absorbs that much projectile damage. Counterplay: basic attacks, instant ground areas (circle, nova, cone, line area) and flanking around the barrier bypass it completely.",
  params: {
    range: metres(0, 12, "Placement range from the owner when not following.", 3),
    radius: metres(1, 6, "Radius of the projectile-blocking field.", 2.5),
    seconds: seconds(0.5, 8, "Duration.", 2.5),
    integrity: { kind: "number", min: 0, max: 2000, def: 0, unit: "damage", doc: "0 = indestructible for the duration; above 0 = projectile damage absorbed before shattering." },
    follow: { kind: "bool", def: false, doc: "Barrier moves centred on the owner." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    const follow = n.p.follow as boolean;
    if (follow && !o.alive) return;
    if (!claimSingleSpawn(rt, x, n, c)) return;
    enforceZoneCap(rt, x.seat, x.prog.id, n.idx, 1);
    const k = childCtx(c);
    k.targetId = 0;
    if (follow) {
      k.x = o.x;
      k.y = o.y;
    } else if (n.atCast) {
      const range = n.p.range as number;
      const dx = c.ax - c.x;
      const dy = c.ay - c.y;
      const d = Math.sqrt(dx * dx + dy * dy);
      if (d <= range || d < 1e-6) {
        k.x = c.ax;
        k.y = c.ay;
      } else {
        k.x = c.x + (dx / d) * range;
        k.y = c.y + (dy / d) * range;
      }
    }
    spawnZone(rt, x, n, k, {
      mode: "barrier",
      radius: n.p.radius as number,
      ticks: ticksOf(rt, n.p.seconds as number),
      first: 0,
      interval: 0,
      followId: follow ? o.id : 0,
      revealRange: 0,
      hp: n.p.integrity as number,
    });
  },
  value(pr, n) {
    const secs = n.p.seconds as number;
    const radius = n.p.radius as number;
    const hp = n.p.integrity as number;
    const follow = n.p.follow as boolean;
    const size = 0.6 + 0.4 * (radius / 2.5);
    // Indestructible (hp === 0) sits strictly above any finite damage cap.
    const durFactor = hp > 0 ? 0.35 + 0.55 * (hp / (hp + pr.k("barrierIntegrityRef"))) : 1;
    const placement = follow ? 1.2 : 0.85 + 0.15 * reach(pr, n.p.range as number);
    return pr.k("projectileBlockPerSecond") * secs * size * durFactor * placement;
  },
};
