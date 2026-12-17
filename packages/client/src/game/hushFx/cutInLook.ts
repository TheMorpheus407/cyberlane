// HUSH's ultimate announcement: his illustration on the shared banner, bone white as the second colour, and his
// emblem, the row of five candle flames, beside the title.
import type { CutInLook } from "../sudoFx/cutIn.ts";
import { FLAME_COUNT } from "./layout.ts";

const SVG_NS = "http://www.w3.org/2000/svg";
const BONE = "#ede6d8";
const CANDLE = "#ffb85c";
/** One flame of the emblem in a 6 by 14 cell: a round body drawn up into a soft tip, on a short candle. */
const FLAME_PATH = "M3 1 C4.6 3.6 5.6 5 5.6 6.8 A2.6 2.6 0 0 1 0.4 6.8 C0.4 5 1.4 3.6 3 1 Z";

function fiveFlames(): SVGSVGElement {
  const svg = document.createElementNS(SVG_NS, "svg");
  svg.setAttribute("viewBox", "0 0 32 32");
  for (let i = 0; i < FLAME_COUNT; i++) {
    const g = document.createElementNS(SVG_NS, "g");
    g.setAttribute("transform", `translate(${1 + i * 6.2} 9)`);
    const flame = document.createElementNS(SVG_NS, "path");
    flame.setAttribute("d", FLAME_PATH);
    flame.setAttribute("fill", CANDLE);
    const candle = document.createElementNS(SVG_NS, "rect");
    candle.setAttribute("x", "1.6");
    candle.setAttribute("y", "10.4");
    candle.setAttribute("width", "2.8");
    candle.setAttribute("height", "4.4");
    candle.setAttribute("fill", BONE);
    g.append(flame, candle);
    svg.appendChild(g);
  }
  return svg;
}

export const HUSH_CUT_IN: CutInLook = {
  artUrl: () => new URL("../../../../../art/ui/gen/portraits/hush.webp", import.meta.url).href,
  // The band shows a wide slice of the tall illustration: the lens bar with its five lights and the respirator.
  focus: "50% 17%",
  tag: "HUSH // EVERREST MUTUAL",
  accent: BONE,
  glyph: { draw: fiveFlames, spins: false },
};
