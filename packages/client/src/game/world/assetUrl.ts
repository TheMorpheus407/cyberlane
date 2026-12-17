import type { ShopName } from "./shopPlan.ts";

type WorldImage = ShopName | "road" | "paving" | "roof" | "hedge" | "plant" | "service" | "tenement" | "skyline" | "grate" | "manhole";

export function worldImage(name: WorldImage): string {
  return new URL(`../../../../../art/world/gen/${name}.webp`, import.meta.url).href;
}
