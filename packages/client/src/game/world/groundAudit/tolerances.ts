// What the ground audit lets pass. Each rule says what a player would see when it breaks.
import { ROOF_Y } from "../fields.ts";
import { STAND, type Measure } from "./measure.ts";

/** A sign this close to a body beside it hangs on that body. */
const MOUNT = 0.15;

/** Drawn height of a street piece against the figures (1.7 to 2.3 m tall): the range a real one of its kind has. */
export const PROPORTION: Record<string, [number, number]> = {
  bench: [0.65, 1.1],
  planter: [0.45, 1.3], "planter-hazel": [0.45, 1.3], "planter-rain": [0.45, 1.3],
  vehicle: [1.8, 3.2], "market-hauler": [1.8, 3.2],
  "quay-lantern": [1.5, 5.5],
  street_bollard_lamp: [0.8, 2.0],
  street_lamp_neon: [2.2, 5.5],
  vending_glow: [1.6, 2.3],
  street_bike: [0.85, 1.3],
  neon_signboard: [0.8, 1.9],
  street_holdfast_booth: [1.9, 3.2],
};

/** How deep the drawn geometry of a lamp, street piece, bench, planter, van, booth or sign may reach into its neighbour's
 *  (a kerb's or rail's part above the deck, a house, a front, the kit, another piece): no visible penetration, the
 *  rest is the rounding of the slabs. */
const CLASH = 0.02;

/** floats, hangs, sunk, walkable, clash and crowded are visible at a glance; the others are measured and may only get fewer. */
export type Rule = "floats" | "hangs" | "sunk" | "walkable" | "clash" | "crowded" | "loose" | "overlap" | "size" | "back";

export interface Violation {
  rule: Rule;
  text: string;
}

/** How deep a piece may stand in the surface under it before a visible part of it is buried. */
function sinkLimit(m: Measure): number {
  // Edge castings and curbs stand on the floor with their backs against the deck.
  if (m.family === "wall") return ROOF_Y + 0.05;
  if (m.family === "foundation") return Infinity;
  // A sign's frame may start below the deck; buildings sit on a plinth.
  if (m.name.startsWith("sign_") || m.family === "building" || m.family === "lower") return 0.2;
  return Math.max(0.06, 0.05 * m.height);
}

/** The skyline towers rise out of the drops beside the bases, their feet in the dark below the deck; the rim's
 *  castings stand on the floor with their backs over the drop. */
function rootless(m: Measure): boolean {
  return m.family === "foundation" || m.family === "wall" || m.name.startsWith("skyline_tower_");
}

function where(under: Measure["under"], gap: number): string {
  return Number.isFinite(gap) ? `${gap.toFixed(2)} m above the ${under}` : "over an open drop";
}

export function violations(m: Measure): Violation[] {
  const out: Violation[] = [];
  const add = (rule: Rule, text: string): void => { out.push({ rule, text }); };
  if (!rootless(m) && m.mountGap > MOUNT) {
    const sign = m.name.startsWith("sign_") ? `, ${m.mountGap.toFixed(2)} m from the nearest facade` : "";
    if (m.lift > STAND) add("floats", `floats ${where(m.under, m.lift)}${sign}`);
    else if (m.hanging > 0.25) add("hangs", `${Math.round(m.hanging * 100)}% of its feet hang ${where(m.reachOver, m.reach)}`);
  }
  if (!rootless(m) && m.sink > sinkLimit(m)) add("sunk", `sunk ${m.sink.toFixed(2)} m`);
  if (m.intrusion > 0.1) add("walkable", `reaches ${m.intrusion.toFixed(2)} m into the walkable area`);
  if (m.clash > CLASH) add("clash", `stands ${m.clash.toFixed(2)} m in ${m.clashWith}`);
  if (m.lampGap < m.lampRoom - 1e-6) add("crowded", `${m.lampGap.toFixed(2)} m from ${m.lampWith} (lamps keep ${m.lampRoom} m)`);
  if (m.loose > 0.05) add("loose", `a part of ${m.loose.toFixed(2)} m hangs in the air without support`);
  if (m.overlap > 0.3) add("overlap", `runs ${m.overlap.toFixed(2)} m into ${m.overlapWith}`);
  const range = PROPORTION[m.name];
  if (range && (m.height < range[0] || m.height > range[1])) add("size", `${m.height.toFixed(2)} m tall beside a figure (a ${m.name} is ${range[0]} to ${range[1]} m)`);
  if (m.front > m.back + 0.5 && m.back < 1.5) add("back", `turns its back to the street (walkable ${m.back.toFixed(1)} m behind, ${m.front.toFixed(1)} m in front)`);
  return out;
}
