// The look of VOLTY's ultimate banner: his illustration in his sponsor's colours, and the sponsor's mark beside the
// title. He is Higgsfield's mascot (`docs/characters/volty.md`).
import type { CutInLook } from "../sudoFx/cutIn.ts";

const SVG_NS = "http://www.w3.org/2000/svg";
/** Higgsfield's lime and black as its published icon has them (`art/models/operatives/volty/brand/`). */
export const HIGGSFIELD_LIME = "#D1FE17";
const HIGGSFIELD_BLACK = "#131313";
let marks = 0;

/**
 * The published icon: the black mark on its lime tile. The mark is Higgsfield's published file
 * (`art/models/operatives/volty/brand/higgsfield_glyph.svg`, view box 0 0 20 20), loaded as it is; its shape cuts
 * the black out of a full square, so the mark keeps the icon's black.
 */
function higgsfieldIcon(): SVGSVGElement {
  const svg = document.createElementNS(SVG_NS, "svg");
  svg.setAttribute("viewBox", "0 0 32 32");
  const tile = document.createElementNS(SVG_NS, "rect");
  tile.setAttribute("width", "32");
  tile.setAttribute("height", "32");
  tile.setAttribute("rx", "7");
  tile.setAttribute("fill", HIGGSFIELD_LIME);
  const mask = document.createElementNS(SVG_NS, "mask");
  mask.id = `higgsfield-mark-${++marks}`;
  mask.setAttribute("style", "mask-type: alpha");
  const file = document.createElementNS(SVG_NS, "image");
  file.setAttribute("href", new URL("../../../../../art/models/operatives/volty/brand/higgsfield_glyph.svg", import.meta.url).href);
  // The mark fills about seven tenths of the tile, as in the published icon.
  file.setAttribute("x", "4.6");
  file.setAttribute("y", "5.2");
  file.setAttribute("width", "22.8");
  file.setAttribute("height", "22.8");
  mask.append(file);
  const mark = document.createElementNS(SVG_NS, "rect");
  mark.setAttribute("width", "32");
  mark.setAttribute("height", "32");
  mark.setAttribute("fill", HIGGSFIELD_BLACK);
  mark.setAttribute("mask", `url(#${mask.id})`);
  svg.append(mask, tile, mark);
  return svg;
}

export const VOLTY_CUT_IN: CutInLook = {
  // The banner is a crop of his illustration in the sponsor's colours.
  artUrl: () => new URL("../../../../../art/vfx/gen/volty/cutin_volty.webp", import.meta.url).href,
  tag: "VOLTY // RENDERED BY HIGGSFIELD",
  accent: HIGGSFIELD_LIME,
  fallbackTitle: "GENERATE",
  glyph: { draw: higgsfieldIcon, spins: false },
};
