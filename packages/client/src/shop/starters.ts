import type { CompiledProgram, ProgramDef, Standing } from "@cyberlane/sim";
import { DEFAULT_CATALOGUE, programAmounts } from "@cyberlane/sim";
import { sourceText } from "../programs/describe.ts";

export const CATALOGUE_PROGRAMS: ProgramDef[] = DEFAULT_CATALOGUE.programs.map(entry => entry.def);
export const STARTERS: ProgramDef[] = DEFAULT_CATALOGUE.programs.filter(entry => entry.kind === "active").map(entry => entry.def);
export const PASSIVES: ProgramDef[] = DEFAULT_CATALOGUE.programs.filter(entry => entry.kind === "passive").map(entry => entry.def);

export function amountLabelForBlock(block: string): string {
  if (block === "dmg.dot") return "Damage/s";
  if (block === "def.heal") return "Heal";
  if (block === "def.shield") return "Shield";
  return "Damage";
}

export function starterFacts(program: CompiledProgram, standing?: Standing): { label: string; value: string }[] {
  const facts: { label: string; value: string }[] = [];
  if (standing) {
    const amounts = programAmounts(program, standing);
    if (amounts.length > 0) facts.push({ label: amountLabelForBlock(amounts[0].block), value: amounts[0].breakdown.text });
  }
  if (facts.length === 0) {
    const dash = program.nodes.find(({ block }) => block === "mob.dash");
    if (dash) facts.push({ label: "Distance", value: `${dash.p.distance} m` });
    const steal = program.nodes.find(({ block }) => block === "def.lifesteal");
    if (steal) facts.push({ label: "Life drain", value: `${Math.round((steal.p.pct as number) * 100)}%` });
    const slow = program.nodes.find(({ block }) => block === "cc.slow");
    if (slow) facts.push({ label: "Slow", value: `${Math.round((slow.p.pct as number) * 100)}%` });
    const exec = program.nodes.find(({ block }) => block === "dmg.execute");
    if (exec) facts.push({ label: "Execute", value: `${Math.round((exec.p.threshold as number) * 100)}%` });
  }
  const split = program.nodes.find(({ block }) => block === "del.split");
  if (split) facts.push({ label: "Bolts", value: `+${split.p.count} · ${split.p.spread} m` });
  const chain = program.nodes.find(({ block }) => block === "del.chain");
  if (chain) facts.push({ label: "Arc", value: `${chain.p.jumps} jumps · ${chain.p.jumpRange} m` });
  const timer = program.sources.find(({ block }) => block === "rch.time");
  if (timer) facts.push({ label: "Recharge", value: sourceText(timer) });
  return facts;
}
