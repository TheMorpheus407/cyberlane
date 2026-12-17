// Basic-attack evasion/block (def.evasion): causes incoming basic attacks to miss for a duration or hit count.
import { controllable, liveUnit } from "../api.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { appliedSeconds, armourFactor, holdTicks, seconds } from "./common.ts";

export const defEvasion: BlockSpec = {
  id: "def.evasion",
  axis: "def",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  sustainable: true,
  summary: "Causes incoming enemy basic attacks to miss, dealing no damage and triggering no on-hit Daemons.",
  note: "With `hits` = 0, evades all basic attacks for the full duration; with `hits` > 0, blocks up to that many basic attacks before ending. Counterplay: Programs and area effects ignore evasion completely; finite hit-count blocks can be stripped quickly by Drones or rapid fire.",
  params: {
    seconds: seconds(0.5, 10, "Duration.", 2.5),
    hits: { kind: "number", min: 0, max: 10, integer: true, def: 0, unit: "", doc: "0 = evade all attacks during the window; above 0 = maximum attacks blocked." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "evasion", {
      value: n.p.hits as number,
      ticks: holdTicks(rt, c, n.p.seconds as number),
    });
  },
  value(pr, n, env) {
    const secs = appliedSeconds(pr, n.p.seconds as number, env);
    const hits = n.p.hits as number;
    const rate = Math.max(0.5, pr.k("evasionHitsPerSecond"));
    const effSecs = hits > 0 ? (secs * hits) / (hits + secs * rate * 0.5) : secs;
    const mult = pr.sustained ? pr.k("fightsPerMinute") : 1;
    return pr.k("evasionPerSecond") * effSecs * mult * armourFactor(pr);
  },
};
