// LUX's ultimate announcement: her illustration in the shared banner, framed in pearl and champagne on black,
// the Lux eye beside the title, and one camera flash across the band as it arrives ("Clip that.").
import type { CutInLook } from "../sudoFx/cutIn.ts";

const SVG_NS = "http://www.w3.org/2000/svg";

function shape(tag: "circle" | "path", attrs: Record<string, string>): SVGElement {
  const el = document.createElementNS(SVG_NS, tag);
  for (const [k, v] of Object.entries(attrs)) el.setAttribute(k, v);
  return el;
}

/** The Lux eye: a ring light as an iris with a single lash flick. */
function luxEyeGlyph(): SVGSVGElement {
  const svg = document.createElementNS(SVG_NS, "svg");
  svg.setAttribute("viewBox", "0 0 32 32");
  svg.append(
    shape("circle", { cx: "14", cy: "18", r: "9", fill: "none", stroke: "#fff4e4", "stroke-width": "2.2" }),
    shape("circle", { cx: "14", cy: "18", r: "5.4", fill: "none", stroke: "#f2d39b", "stroke-width": "1" }),
    shape("circle", { cx: "14", cy: "18", r: "1.8", fill: "#fff4e4" }),
    shape("path", { d: "M20.4 11.6 C24 9.6 27 6.6 29.4 2.6 C28.4 7.6 25.6 11.4 21.8 13.2 Z", fill: "#fff4e4" }),
  );
  return svg;
}

const CSS = `
.lux-look .sudo-cutin-frame {
  background: linear-gradient(180deg, #fff4e4 0, #fff4e4 3px, rgba(10, 9, 14, 0.97) 3px, rgba(22, 18, 16, 0.97) calc(100% - 3px), var(--cutin-accent) calc(100% - 3px));
}
/* Her illustration has a flat evening sky beside her; it fades into the black plate so the band ends in lacquer, not in a blue block. */
.lux-look .sudo-cutin-art {
  -webkit-mask-image: linear-gradient(90deg, #000 0%, #000 52%, transparent 86%);
  mask-image: linear-gradient(90deg, #000 0%, #000 52%, transparent 86%);
}
.lux-look .sudo-cutin-title {
  text-shadow: 0 2px 0 rgba(8, 6, 10, 0.9), 0 0 14px rgba(242, 211, 155, 0.7);
}
.lux-look .sudo-cutin-band::after {
  content: "";
  position: absolute;
  inset: 0;
  clip-path: polygon(0 0, 93% 0, 100% 18%, 96% 100%, 0 100%);
  background: #fffaf0;
  opacity: 0;
  pointer-events: none;
}
.lux-look .sudo-cutin-band.active::after {
  animation: luxCutInFlash 260ms ease-out 200ms;
}
@keyframes luxCutInFlash {
  0% { opacity: 0.95; }
  100% { opacity: 0; }
}
`;

export const LUX_CUT_IN: CutInLook = {
  // The splash illustration as the menus already load it; the band shows her eyes to her shoulder and PIP.
  artUrl: () => new URL("../../../../../art/ui/gen/portraits/lux.webp", import.meta.url).href,
  focus: "50% 11%",
  tag: "LUX // LIVE",
  fallbackTitle: "CLIP THAT",
  accent: "#f2d39b",
  glyph: { draw: luxEyeGlyph, spins: false },
  style: { className: "lux-look", css: CSS },
};
