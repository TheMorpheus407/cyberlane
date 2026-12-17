// Price previews outside a match: the same validation and the same P(E) the rules core charges, from the public
// content alone. A client shows prices with it while a player edits a build; a bot plans its purchases with it.
// A preview knows nothing about a running match, so it cannot include reservations; the authoritative figure
// for a transaction is the answer to a `quote` command.
import type { BalanceData, PricingData } from "../content/data.ts";
import { compileRules } from "../content/rules.ts";
import { BLOCKS } from "../programs/registry.ts";
import type { Standing } from "../programs/types.ts";
import type { CompileResult } from "../programs/validate.ts";
import { compileProgram } from "../programs/validate.ts";
import type { AmountBreakdown, BuildCatalogue, CatalogueData, CatalogueOptions, CatalogueStep, ProgramCatalogue, StatEntry, ValueBreakdown } from "../shop/index.ts";
import { DEFAULT_CATALOGUE, additionSteps, buildCatalogue, describeAmount, describeValue, findStep, programCatalogue, statEntries } from "../shop/index.ts";
import type { BuildRequest } from "../systems/commands.ts";
import type { BuildProblem } from "../systems/transaction.ts";
import { normaliseBuild } from "../systems/transaction.ts";
import type { PriceBreakdown } from "./price.ts";
import { createPriceContext, priceBuild, provisionalCoefficients, standingStats } from "./price.ts";

export interface Preview {
  /** P(E) of a build in Credits, or -1 if the build is not legal. */
  price(build: unknown): number;
  /** The breakdown of a build, or the reasons why it is not legal. */
  explain(build: unknown): PriceBreakdown | BuildProblem;
  /** Checks one Program definition. */
  validate(program: unknown): CompileResult;
  /** Reference reaction time in seconds that prices assume in this mode. */
  reaction: number;
  /** A coefficient of content/pricing.json by name. */
  coefficient(name: string): number;
  /** Coefficient names marked provisional in the pricing data (awaiting balancing round fit). */
  provisional(): string[];
  /** Standing stats for a build's Augment levels (for scaling readouts). */
  standing(augments?: Record<string, number>): Standing;
  /** Resolves an Amount against `augments` into a live breakdown such as "20 + 50% Weapon power = 45". */
  describeAmount(raw: unknown, augments?: Record<string, number>): AmountBreakdown;
  /** Resolves any valued parameter (Amount or scaled numeric parameter) on a block against `augments`. */
  describeValue(blockId: string, param: string, node: Record<string, unknown>, augments?: Record<string, number>): ValueBreakdown;
  /** Full shop catalogue for `build` (stats, equipped Programs, additions, all steps). */
  catalogue(build: BuildRequest, data?: CatalogueData, options?: CatalogueOptions): BuildCatalogue;
  /** All body stats with step up and step down for `build`. */
  statEntries(build: BuildRequest, data?: CatalogueData): StatEntry[];
  /** All valid steps for one equipped Program of `build`. */
  programCatalogue(build: BuildRequest, programId: string, data?: CatalogueData, options?: CatalogueOptions): ProgramCatalogue | null;
  /** All active starters and attack passives that can be added to `build`. */
  additionSteps(build: BuildRequest, data?: CatalogueData): CatalogueStep[];
  /** Finds and validates one catalogue step by stable id. */
  findStep(build: BuildRequest, stepId: string, data?: CatalogueData, options?: CatalogueOptions): CatalogueStep | null;
}

/**
 * `balance` is the balance in effect for the match (with the mode's overrides), `windowTicks` the length of the
 * mode's command window: both shape prices.
 */
export function createPreview(balance: BalanceData, pricing: PricingData, windowTicks: number, teamSize = 1): Preview {
  const rules = compileRules(balance);
  const pc = createPriceContext(rules, pricing, windowTicks, teamSize);
  const explain = (build: unknown): PriceBreakdown | BuildProblem => {
    const next = normaliseBuild(rules, build);
    if ("reason" in next) return next;
    return priceBuild(pc, next.augments, next.programs);
  };
  return {
    price(build: unknown): number {
      const r = explain(build);
      return "reason" in r ? -1 : r.total;
    },
    explain,
    validate(program: unknown): CompileResult {
      return compileProgram(program, BLOCKS, rules.programs);
    },
    reaction: pc.reaction,
    coefficient(name: string): number {
      const v = pc.coefficients[name];
      if (v === undefined) throw new Error(`pricing: no coefficient "${name}"`);
      return v;
    },
    provisional(): string[] {
      return provisionalCoefficients(pricing);
    },
    standing(augments: Record<string, number> = {}): Standing {
      return standingStats(rules, augments);
    },
    describeAmount(raw: unknown, augments: Record<string, number> = {}): AmountBreakdown {
      return describeAmount(raw, standingStats(rules, augments));
    },
    describeValue(blockId: string, param: string, node: Record<string, unknown>, augments: Record<string, number> = {}): ValueBreakdown {
      const ps = BLOCKS[blockId]?.params[param];
      if (!ps) return { base: 0, unit: "", terms: [], unclamped: 0, total: 0, max: 0, capped: false, hasScaling: false, text: "" };
      const rawScale = node.scale;
      const scales = typeof rawScale === "object" && rawScale !== null && !Array.isArray(rawScale) ? (rawScale as Record<string, Record<string, number>>) : undefined;
      return describeValue(blockId, param, ps, node, scales, standingStats(rules, augments));
    },
    catalogue(build: BuildRequest, data: CatalogueData = DEFAULT_CATALOGUE, options?: CatalogueOptions): BuildCatalogue {
      return buildCatalogue(pc, build, data, options);
    },
    statEntries(build: BuildRequest, data: CatalogueData = DEFAULT_CATALOGUE): StatEntry[] {
      return statEntries(pc, build, data);
    },
    programCatalogue(build: BuildRequest, programId: string, data: CatalogueData = DEFAULT_CATALOGUE, options?: CatalogueOptions): ProgramCatalogue | null {
      return programCatalogue(pc, build, programId, data, options);
    },
    additionSteps(build: BuildRequest, data: CatalogueData = DEFAULT_CATALOGUE): CatalogueStep[] {
      return additionSteps(pc, build, data);
    },
    findStep(build: BuildRequest, stepId: string, data: CatalogueData = DEFAULT_CATALOGUE, options?: CatalogueOptions): CatalogueStep | null {
      return findStep(pc, build, stepId, data, options);
    },
  };
}
