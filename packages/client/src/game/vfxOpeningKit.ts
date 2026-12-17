import data from "../../../../art/vfx/gen/opening/kit.json" with { type: "json" };
import { KIT_TABLE } from "./worldLibrary.ts";
import type { DrawablePart, KitLibrary } from "./world/kit.ts";
import { OpeningMeshLibrary } from "./vfxOpeningMesh.ts";

const library = new OpeningMeshLibrary(data);

/** Flat paving carriers share the full view's plan, painting, lighting and fog. */
export function openingKit(): KitLibrary<DrawablePart> {
  const templates = new Map<string, DrawablePart>();
  for (const name of Object.keys(data.models)) {
    templates.set(name, { name, entry: KIT_TABLE[name], meshes: library.get(name) });
  }
  return { templates, table: KIT_TABLE, missing: [] };
}
