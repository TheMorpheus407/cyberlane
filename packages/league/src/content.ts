// Loads maps, balance and modes from content/. The only file access the match runner needs besides its output.
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import type { BalanceData, MapData, ModeData, PricingData } from "@cyberlane/sim";
import { createHasher, mergeBalance } from "@cyberlane/sim";

export const CONTENT_DIR = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..", "content");

export interface MatchContent {
  mapId: string;
  modeId: string;
  map: MapData;
  balance: BalanceData;
  mode: ModeData;
  /** Coefficients of the price function (content/pricing.json). */
  pricing: PricingData;
  /** Fingerprints of the content files, so that a replay can tell whether it runs on the same data. */
  fingerprint: { map: string; balance: string; mode: string; pricing: string };
}

function fingerprint(text: string): string {
  const h = createHasher();
  h.str(text);
  return h.digest();
}

export function loadContent(mapId: string, modeId: string, dir: string = CONTENT_DIR): MatchContent {
  if (!/^[a-z0-9-]+$/.test(mapId)) throw new Error(`invalid map id "${mapId}"`);
  const mapText = readFileSync(join(dir, "maps", `${mapId}.json`), "utf8");
  const balanceText = readFileSync(join(dir, "balance.json"), "utf8");
  const pricingText = readFileSync(join(dir, "pricing.json"), "utf8");
  const modes = JSON.parse(readFileSync(join(dir, "modes.json"), "utf8")) as Record<string, ModeData>;
  const mode = modes[modeId];
  if (!mode) throw new Error(`unknown mode "${modeId}" (known: ${Object.keys(modes).join(", ")})`);
  if (!mode.maps.includes(mapId)) throw new Error(`mode ${modeId} is not played on ${mapId} (maps: ${mode.maps.join(", ")})`);
  // Measuring a rule variant or a coefficient without editing the content files: CYBERLANE_BALANCE is a JSON
  // patch laid over balance.json (unknown keys are refused), CYBERLANE_PRICING a JSON object of coefficient
  // values. Both reach every process and worker of a run through the environment, and both are part of the
  // fingerprints, so a journal or a replay never mixes runs with different rules.
  const balancePatch = process.env.CYBERLANE_BALANCE ?? "";
  const pricingPatch = process.env.CYBERLANE_PRICING ?? "";
  let balance = JSON.parse(balanceText) as BalanceData;
  if (balancePatch !== "") balance = mergeBalance(balance, JSON.parse(balancePatch) as unknown);
  const pricing = JSON.parse(pricingText) as PricingData;
  if (pricingPatch !== "") {
    const values = JSON.parse(pricingPatch) as Record<string, number>;
    for (const name of Object.keys(values)) {
      if (typeof values[name] !== "number") throw new Error(`CYBERLANE_PRICING: "${name}" must be a number`);
      pricing.coefficients[name] = { value: values[name], why: pricing.coefficients[name]?.why ?? "set through CYBERLANE_PRICING" };
    }
  }
  return {
    mapId,
    modeId,
    map: JSON.parse(mapText) as MapData,
    balance,
    mode,
    pricing,
    fingerprint: {
      map: fingerprint(mapText),
      balance: fingerprint(balanceText + balancePatch),
      mode: fingerprint(JSON.stringify(mode)),
      pricing: fingerprint(pricingText + pricingPatch),
    },
  };
}
