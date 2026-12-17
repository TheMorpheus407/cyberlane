// The recipe probe: the example Programs in content/programs/examples are checked against the vocabulary and
// priced. Each file rebuilds one mechanic class from the forty recipes of docs/design/ability-survey.md,
// section 6, with own names and own numbers; it says how faithful it is and which blocks are missing.
import * as fs from "node:fs";
import { join } from "node:path";
import type { BalanceData, PriceBreakdown, PricingData, ProgramDef } from "@cyberlane/sim";
import { createPreview } from "@cyberlane/sim";
import { CONTENT_DIR } from "./content.ts";

export interface RecipeFile {
  file: string;
  /** Number of the recipe in the survey, section 6.2. */
  recipe: number;
  /** The mechanic class, in own words. */
  class: string;
  fidelity: "full" | "approximate";
  /** Blocks or parameters that the rebuild had to do without. */
  missing: string[];
  programs: ProgramDef[];
}

export interface RecipeResult {
  file: string;
  recipe: number;
  class: string;
  fidelity: string;
  missing: string[];
  /** True if every Program compiles and the Programs form a legal build together. */
  valid: boolean;
  errors: string[];
  /** P(E) of the recipe's Programs as one build on the regulation Operative. */
  price: number;
  breakdown: PriceBreakdown | null;
}

/** Recipes of the survey for which no example exists, with the block that is missing first of all. */
export const NOT_BUILT: { recipe: number; missing: string }[] = [
  { recipe: 6, missing: "wld.pet (a summoned unit with its own attack and aura); trg.on_cast for the cast counter" },
  { recipe: 11, missing: "wld.wall with def.projectile_destroy (an object that stops enemy shots); del.vector" },
  { recipe: 12, missing: "mob.portal (a passage through terrain that both teams can use)" },
  { recipe: 13, missing: "def.revive (return from lethal damage after a delay)" },
  { recipe: 14, missing: "def.rewind (position and Integrity of some seconds ago)" },
  { recipe: 15, missing: "def.parry (a window that negates and answers what it caught)" },
  { recipe: 18, missing: "cc.banish and wld.clone" },
  { recipe: 19, missing: "wld.wall (passable, with an effect on crossing), wld.clone, del.vector" },
  { recipe: 23, missing: "frm.combine (Programs assembled from components at run time)" },
  { recipe: 24, missing: "wld.wall and ter.destroy; needs a navigation grid that can change" },
  { recipe: 25, missing: "frm.kit_swap (a state that swaps the set of castable Programs)" },
  { recipe: 26, missing: "no example file yet (cc.forced_attack is implemented)" },
  { recipe: 27, missing: "cc.return_target (send a unit back to a marked position)" },
  { recipe: 28, missing: "mob.portal with wld.destructible" },
  { recipe: 30, missing: "def.revive on a dead ally" },
  { recipe: 31, missing: "def.rewind and def.invulnerable" },
  { recipe: 32, missing: "hit.projectile_interaction (a zone that changes friendly shots passing through)" },
  { recipe: 33, missing: "cc.suppress with a destructible carrier and a conditional execute" },
  { recipe: 36, missing: "wld.anchor with act.mode_select, wld.smoke and st.vulnerable" },
  { recipe: 37, missing: "msc.isolate (a separate arena for two units)" },
];

export function loadRecipes(dir: string = join(CONTENT_DIR, "programs", "examples")): RecipeFile[] {
  // readdirSync is not declared in packages/node-min.d.ts, which this package does not own.
  const list = (fs as unknown as { readdirSync(path: string): string[] }).readdirSync(dir);
  const out: RecipeFile[] = [];
  for (const file of list.filter((f) => f.endsWith(".json")).sort()) {
    const data = JSON.parse(fs.readFileSync(join(dir, file), "utf8")) as Omit<RecipeFile, "file">;
    out.push({ file, recipe: data.recipe, class: data.class, fidelity: data.fidelity, missing: data.missing ?? [], programs: data.programs ?? [] });
  }
  return out;
}

export function probeRecipes(balance: BalanceData, pricing: PricingData, windowTicks: number, recipes: RecipeFile[] = loadRecipes()): RecipeResult[] {
  const preview = createPreview(balance, pricing, windowTicks);
  return recipes.map((r) => {
    const b = preview.explain({ augments: {}, programs: r.programs });
    const ok = !("reason" in b);
    return {
      file: r.file,
      recipe: r.recipe,
      class: r.class,
      fidelity: r.fidelity,
      missing: r.missing,
      valid: ok,
      errors: ok ? [] : b.errors,
      price: ok ? b.total : 0,
      breakdown: ok ? b : null,
    };
  });
}

/** The probe as text: one block per recipe with its price and the lines of its breakdown. */
export function formatRecipes(results: RecipeResult[], verbose: boolean): string {
  const lines: string[] = [];
  const valid = results.filter((r) => r.valid).length;
  lines.push(`${results.length} example recipes, ${valid} valid; ${results.filter((r) => r.fidelity === "full").length} full, ${results.filter((r) => r.fidelity !== "full").length} approximate`);
  lines.push("");
  lines.push("recipe  file                     fidelity     P(E)   Programs (price, uses per minute)");
  for (const r of results) {
    const programs = r.breakdown ? r.breakdown.programs.map((p) => `${p.id} ${Math.round(p.credits)} (${p.usesPerMinute.toFixed(1)}/min)`).join(", ") : "INVALID: " + r.errors.join(" | ");
    lines.push([String(r.recipe).padStart(6), " ", r.file.replace(".json", "").padEnd(24), r.fidelity.padEnd(11), String(r.price).padStart(6), "  ", programs].join(" "));
    if (verbose && r.breakdown) {
      for (const p of r.breakdown.programs) {
        for (const l of p.lines) lines.push(`${"".padEnd(12)}${p.id.padEnd(12)} ${l.path.padEnd(40)} ${l.block.padEnd(18)} ${l.term.padEnd(34)} ${l.credits.toFixed(0).padStart(7)}`);
      }
      if (r.missing.length > 0) lines.push(`${"".padEnd(12)}missing: ${r.missing.join("; ")}`);
      lines.push("");
    }
  }
  lines.push("");
  lines.push("not built, with the block that is missing:");
  for (const n of NOT_BUILT) lines.push(`${String(n.recipe).padStart(6)}  ${n.missing}`);
  return lines.join("\n");
}
