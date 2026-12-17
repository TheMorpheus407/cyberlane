// Sticky hit rule (hit.stick): attaches a travelling shot's `onEnd` payload to the first unit hit until `delay`
// seconds pass, then detonates at that unit's live position.
// Counterplay: visible timer icon on the stuck unit; `def.cleanse` with scope `all` strips the charge early;
// stasis or shields absorb the detonation; allies spread away before the fuse ends.
import { run } from "../api.ts";
import type { BlockSpec, FxCtx } from "../types.ts";
import { blockable, seconds } from "./common.ts";

export const hitStick: BlockSpec = {
  id: "hit.stick",
  axis: "hit",
  tier: 2,
  category: "hit",
  status: "done",
  summary: "Sticks to the first unit hit and detonates the line's `onEnd` at that unit's live position after `delay` seconds.",
  note: "Counterplay: visible status timer on the carrier; `def.cleanse` (scope `all`) removes it before detonation, stasis or shields block the blast, and allies can move away during the fuse.",
  params: {
    delay: seconds(0.5, 5, "Fuse time before `onEnd` detonates at the stuck unit's position.", 2),
  },
  slots: {},
  pulse(rt, _n, s, t) {
    const line = s.exec.prog.nodes[s.value];
    if (!line) return;
    const c: FxCtx = {
      targetId: 0,
      x: t.x,
      y: t.y,
      sx: t.x,
      sy: t.y,
      ax: t.x,
      ay: t.y,
      dx: 1,
      dy: 0,
      aimId: 0,
      dist: s.dist,
      stacks: s.stacks,
      mul: s.mul,
      self: false,
      hold: false,
    };
    run(rt, s.exec, line, "onEnd", c);
  },
  value(pr, n) {
    return blockable(pr, n) ? pr.k("blockedByDrones") : 1;
  },
};
