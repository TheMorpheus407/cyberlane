// Vite asset URL lookup for shop-specific tiles under art/icons/shop/ plus round16 tiles.
import { parseTile } from "../programs/focus.ts";
import { iconUrl } from "../programs/iconUrls.ts";

const SHOP_TILES = import.meta.glob("../../../../art/icons/shop/*.png", {
  eager: true,
  query: "?url",
  import: "default",
}) as Record<string, string>;

const SHOP_PREFIX = "../../../../art/icons/shop/";

/** Resolves either a "shop/<slug>" tile or a standard round16 "<set>/<nn>" tile to its bundled asset URL. */
export function sheetTileUrl(code: string): string {
  if (code.startsWith("shop/")) {
    const url = SHOP_TILES[`${SHOP_PREFIX}${code.slice(5)}.png`];
    if (url) return url;
    return iconUrl("utility", 15);
  }
  const ref = parseTile(code);
  return iconUrl(ref.set, ref.tile);
}
