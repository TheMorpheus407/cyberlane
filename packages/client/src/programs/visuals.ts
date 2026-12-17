// Everything the HUD shows of a Program, in one place and cached per definition: the compiled info (model.ts),
// the description generated from the definition (describe.ts), the icon of its main focus and the tint of its
// damage type (focus.ts, iconUrls.ts). The focus is chosen with the Program's own price breakdown, priced alone
// on the regulation Operative, so that the same definition always shows the same icon.
import type { PriceBreakdown, Preview, ProgramDef } from "@cyberlane/sim";
import { describeProgram } from "./describe.ts";
import { programIcon } from "./focus.ts";
import { iconTintFilter, iconUrl } from "./iconUrls.ts";
import type { ProgramBook } from "./model.ts";
import type { ProgramVisual } from "./visual.ts";

export type { ProgramVisual } from "./visual.ts";

export class ProgramVisuals {
  private readonly book: ProgramBook;
  private readonly preview: Preview;
  private readonly cache = new Map<string, ProgramVisual | null>();

  constructor(book: ProgramBook, preview: Preview) {
    this.book = book;
    this.preview = preview;
  }

  of(def: ProgramDef): ProgramVisual | null {
    const key = JSON.stringify(def);
    const hit = this.cache.get(key);
    if (hit !== undefined) return hit;
    const info = this.book.info(def);
    let out: ProgramVisual | null = null;
    if (info) {
      const r = this.preview.explain({ augments: {}, programs: [def] });
      const alone = "programs" in r ? ((r as PriceBreakdown).programs[0] ?? null) : null;
      const icon = programIcon(info.prog, alone ?? undefined);
      out = {
        info,
        desc: describeProgram(info.prog, alone ?? undefined),
        icon: { set: icon.set, tile: icon.tile, url: iconUrl(icon.set, icon.tile), filter: iconTintFilter(icon.damageType) },
        alone,
      };
    }
    if (this.cache.size > 300) this.cache.clear();
    this.cache.set(key, out);
    return out;
  }
}

/** An icon element for a Program: the tile, tinted for its damage type. Text-free; callers add labels. */
export function iconElement(v: ProgramVisual | null, cls = "prog-icon"): HTMLImageElement {
  const img = document.createElement("img");
  img.className = cls;
  img.draggable = false;
  img.alt = "";
  if (v) {
    img.src = v.icon.url;
    img.style.filter = v.icon.filter;
  }
  return img;
}
