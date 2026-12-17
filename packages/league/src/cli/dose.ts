// node packages/league/src/cli/dose.ts --objective relay|wrecker|BITE|OVERCLOCK|ESCORT --factor 2 [--alone]
// node packages/league/src/cli/dose.ts --off
//
// Prints a patch for CYBERLANE_BALANCE that scales the effect of one neutral objective (M5), for dose curves:
//
//   CYBERLANE_BALANCE="$(npm run -s dose -- --objective relay --factor 2)" npm run scripts -- duel ...
//
// What "the effect" is, per objective:
//   relay      the income per second (its sight is not scaled)
//   wrecker    Integrity and damage of the mech (the neutral machine is not scaled)
//   BITE       the share of the slow and the damage of the burn
//   OVERCLOCK  both boosts
//   ESCORT     the vision radius of the Sensors
// --alone switches the other two buffs off, so that a curve for one buff is not mixed with the others.
// --off switches every buff and both objectives off (the rules as they were before M5).
import { readFileSync } from "node:fs";
import { join } from "node:path";
import type { BalanceData } from "@cyberlane/sim";
import { parseArgs } from "../args.ts";
import { CONTENT_DIR } from "../content.ts";

const BUFFS = ["ESCORT", "BITE", "OVERCLOCK"];

type Node = Record<string, unknown>;

/** A copy of a Program definition tree with the effect parameters of the buff blocks scaled. */
function scaled(node: unknown, f: number): unknown {
  if (Array.isArray(node)) return node.map((n) => scaled(n, f));
  if (typeof node !== "object" || node === null) return node;
  const src = node as Node;
  const out: Node = {};
  for (const key of Object.keys(src)) out[key] = scaled(src[key], f);
  const num = (key: string, max: number): void => {
    if (typeof src[key] === "number") out[key] = Math.min(max, (src[key] as number) * f);
  };
  if (src.block === "cc.slow") num("pct", 0.9);
  if (src.block === "st.boost") num("amount", 5);
  if (src.block === "wld.sensor") num("vision", 30);
  if (src.block === "dmg.dot" || src.block === "dmg.direct") {
    const a = src.amount;
    if (typeof a === "number") out.amount = a * f;
    else if (typeof a === "object" && a !== null) {
      const amount: Node = {};
      for (const k of Object.keys(a as Node)) amount[k] = typeof (a as Node)[k] === "number" ? ((a as Node)[k] as number) * f : (a as Node)[k];
      out.amount = amount;
    }
  }
  return out;
}

export function dosePatch(balance: BalanceData, objective: string, factor: number, alone: boolean): Record<string, unknown> {
  if (objective === "relay") return { objectives: { relay: { incomePerSecond: balance.objectives.relay.incomePerSecond * factor } } };
  if (objective === "wrecker") {
    const mech = balance.objectives.wrecker.mech;
    return { objectives: { wrecker: { mech: { integrity: mech.integrity * factor, attack: { damage: mech.attack.damage * factor } } } } };
  }
  if (!BUFFS.includes(objective)) throw new Error(`unknown objective "${objective}" (relay, wrecker, ${BUFFS.join(", ")})`);
  const buffs: Record<string, unknown> = { [objective]: { programs: scaled(balance.buffs[objective].programs, factor) } };
  if (alone) for (const other of BUFFS) if (other !== objective) buffs[other] = { implemented: false };
  return { buffs };
}

export function offPatch(): Record<string, unknown> {
  const buffs: Record<string, unknown> = {};
  for (const b of BUFFS) buffs[b] = { implemented: false };
  return { buffs, objectives: { relay: { implemented: false }, wrecker: { implemented: false } } };
}

function main(): number {
  const args = parseArgs(process.argv.slice(2));
  if (args.options.off !== undefined) {
    console.log(JSON.stringify(offPatch()));
    return 0;
  }
  if (!args.options.objective) {
    console.error("usage: dose.ts --objective relay|wrecker|BITE|OVERCLOCK|ESCORT --factor <number> [--alone]   or   dose.ts --off");
    return 1;
  }
  const balance = JSON.parse(readFileSync(join(CONTENT_DIR, "balance.json"), "utf8")) as BalanceData;
  console.log(JSON.stringify(dosePatch(balance, args.options.objective, Number(args.options.factor ?? "1"), args.options.alone !== undefined)));
  return 0;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(err instanceof Error ? err.message : String(err));
  process.exitCode = 1;
}
