// What the league's commands share: the defaults of an evaluation per map, the price preview of a mode (with
// coefficients replaced on the command line), and the parsing of those replacements.
import type { Preview } from "@cyberlane/sim";
import { createPreview, mergeBalance } from "@cyberlane/sim";
import { loadContent } from "../content.ts";
import type { EvalOptions } from "./evaluate.ts";
import { referenceGroup } from "./search.ts";

/** "--set stunPerSecond=140,droneValue=0.1" as a record. */
export function coefficientOverrides(spec: string | undefined): Record<string, number> | undefined {
  if (spec === undefined) return undefined;
  const out: Record<string, number> = {};
  for (const part of spec.split(",")) {
    const eq = part.indexOf("=");
    const value = Number(part.slice(eq + 1));
    if (eq <= 0 || !Number.isFinite(value)) throw new Error(`--set expects name=number pairs, got "${part}"`);
    out[part.slice(0, eq)] = value;
  }
  return out;
}

/** Defaults of an evaluation per map: sample times, safety limit, rounds, and the budget for breakdowns. */
export function evaluationDefaults(mapId: string, modeId: string): { evaluation: EvalOptions; budget: number } {
  const district = mapId === "district";
  return {
    evaluation: {
      map: mapId,
      mode: modeId,
      refs: referenceGroup(),
      sampleMinutes: district ? [5, 10, 15, 20] : [3, 6, 9, 12],
      maxMinutes: district ? 60 : 40,
      seedBase: 101,
      minRounds: district ? 1 : 2,
      maxRounds: district ? 2 : 5,
      band: { low: 0.3, high: 0.7 },
      z: 1.64,
    },
    budget: district ? 2500 : 4500,
  };
}

/** The public price function of a mode, as bots and clients have it. */
export function previewFor(mapId: string, modeId: string, coefficients?: Record<string, number>): Preview {
  const content = loadContent(mapId, modeId);
  const pricing = { version: content.pricing.version, coefficients: { ...content.pricing.coefficients } };
  if (coefficients) for (const name of Object.keys(coefficients)) pricing.coefficients[name] = { value: coefficients[name], why: "set on the command line" };
  return createPreview(mergeBalance(content.balance, content.mode.balanceOverrides), pricing, content.mode.windowTicks, content.mode.teamSize);
}
