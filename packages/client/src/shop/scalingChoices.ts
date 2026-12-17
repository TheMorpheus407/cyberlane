import { BODY_SCALE_STATS, DEFAULT_CATALOGUE } from "@cyberlane/sim";
import type { ProgramStepRowView } from "./sheetTypes.ts";

const bodyStats = new Map(BODY_SCALE_STATS.map(stat => [stat.key, DEFAULT_CATALOGUE.stats[stat.augmentId]]));

export function scalingChoices(rows: ProgramStepRowView[], query: string) {
  const groups = new Map<string, ProgramStepRowView[]>();
  const needle = query.trim().toLowerCase();
  for (const row of rows) {
    const key = (row.pair.up ?? row.pair.down)?.scaleStat;
    const stat = key && key !== "perStack" && key !== "perMetre" ? bodyStats.get(key) : undefined;
    const group = stat?.group ?? "situational";
    if (needle && ![stat?.label, row.pair.label, group, key].some(s => s?.toLowerCase().includes(needle))) continue;
    const bucket = groups.get(group) ?? [];
    bucket.push(row);
    groups.set(group, bucket);
  }
  const order = [...new Set(Object.values(DEFAULT_CATALOGUE.stats).map(s => String(s.group))), "situational"];
  return order.flatMap(label => {
    const items = groups.get(label);
    return items ? [{ label, items: items.sort((a, b) => Number(!!a.pair.up?.dormantScale) - Number(!!b.pair.up?.dormantScale)
      || (a.pair.up?.price ?? Infinity) - (b.pair.up?.price ?? Infinity)
      || a.pair.label.localeCompare(b.pair.label)) }] : [];
  });
}
