import type { ProgramDef } from "@cyberlane/sim";

/** Ids no Program of a build may have in this match: the innate Uplink's (the core refuses another Program under it). */
export function reservedIds(innate: ProgramDef | null): string[] {
  return innate === null ? [] : [innate.id];
}

/** A starting point for "New Program": a plain skillshot that the editor turns into anything. */
export function starterProgram(id: string): ProgramDef {
  return {
    id,
    name: "New Program",
    root: {
      block: "act.active",
      castTime: 0.15,
      charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 8 }] },
      cost: { block: "res.cost", bandwidth: 30 },
      do: [{ block: "del.line", range: 11, width: 1.2, speed: 24, onHit: [{ block: "dmg.direct", amount: 60 }] }],
    },
  };
}

/**
 * An id that is not yet used in `taken` and is none of `reserved`, derived from `base` (lower-case letters, digits,
 * "-" and "_").
 */
export function freeId(base: string, taken: Iterable<string>, reserved: Iterable<string> = []): string {
  const used = new Set(taken);
  for (const id of reserved) used.add(id);
  let root = base.toLowerCase().replace(/[^a-z0-9_-]/g, "-").replace(/^[^a-z0-9]+/, "").slice(0, 24) || "program";
  if (!/^[a-z0-9]/.test(root)) root = `p${root}`;
  if (!used.has(root)) return root;
  for (let i = 2; i < 1000; i++) {
    const id = `${root.slice(0, 28)}-${i}`;
    if (!used.has(id)) return id;
  }
  return `${root.slice(0, 20)}-${used.size}`;
}
