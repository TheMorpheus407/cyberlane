import type { EntityView, ZoneView } from "@cyberlane/protocol";
import { summonKind, type Summon } from "../world/programs/objects.ts";

export type FieldActor = Summon | "ward";
export type FieldTerrain = "pickup" | "brush" | "trap";
export type FieldKind = FieldActor | FieldTerrain;

export function fieldActor(entity: Pick<EntityView, "kind" | "subtype">): FieldActor | undefined {
  return entity.kind === "sensor" && entity.subtype === "ward" ? "ward" : summonKind(entity);
}

export function fieldTerrain(kind: ZoneView["kind"]): FieldTerrain | undefined {
  if (kind === "brush" || kind === "trap" || kind === "pickup") return kind;
}

export function terrainRadius(kind: FieldTerrain, radius: number): number {
  return kind === "trap" || kind === "pickup" ? 1 : Math.max(0.01, radius);
}

/** Both doubles inherit the caster's chassis radius in the simulated view. */
export function chassisScale(kind: string, radius: number, baseRadius: number): number {
  if (kind === "operative" || kind === "clone" || kind === "decoy") return Math.max(1, radius / (baseRadius || 0.5));
  return 1;
}
