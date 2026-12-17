import type { EntityView, ZoneView } from "@cyberlane/protocol";

export const summons = ["turret", "pet", "clone", "decoy"] as const;
export type Summon = typeof summons[number];
export type Terrain = "pillar" | "portal" | "pickup" | "smoke" | "brush";
export type FieldObject = Summon | Terrain;

export function summonKind(entity: Pick<EntityView, "kind" | "subtype">): Summon | undefined {
  if (entity.kind !== "drone") return;
  const kind = entity.subtype;
  if (kind === "turret" || kind === "pet" || kind === "clone" || kind === "decoy") return kind;
}

export const summonBar: Record<Summon, number> = { turret: 1.72, pet: 1.48, clone: 2.32, decoy: 2.32 };

// Both wall spells publish one disk per surviving pillar. Keeping each handle independent leaves a real breach.
export function terrainKind(kind: ZoneView["kind"]): Terrain | undefined {
  if (kind === "wall") return "pillar";
  if (kind === "pickup" || kind === "portal" || kind === "smoke" || kind === "brush") return kind;
  return undefined;
}

export function terrainScale(kind: Terrain, radius: number): [number, number, number] {
  const r = Math.max(0.01, radius);
  if (kind === "pickup") return [0.95, 1, 0.95];
  return [r, kind === "smoke" ? Math.min(1.75, r * 0.7) : 1, r];
}
