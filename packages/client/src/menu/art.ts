import { portraitUrl } from "../assets.ts";
import type { FigureId } from "@cyberlane/protocol";
import faces from "../../../../art/characters/splash/faces.json" with { type: "json" };

const splashes = import.meta.glob("../../../../art/ui/gen/portraits/*.webp", { query: "?url", import: "default", eager: true }) as Record<string, string>;
const keyart = import.meta.glob("../../../../art/ui/gen/keyart.webp", { query: "?url", import: "default", eager: true }) as Record<string, string>;
const placeholder = import.meta.glob("../../../../art/style-exploration/round9/view/lux_splash_a.jpg", { query: "?url", import: "default", eager: true }) as Record<string, string>;

export const heroArt = Object.values(keyart)[0] ?? Object.values(placeholder)[0];
export const heroIsPlaceholder = Object.keys(keyart).length === 0;

export function operativeArt(node: HTMLImageElement, id: FigureId, cropFace = false): void {
  const url = splashes[`../../../../art/ui/gen/portraits/${id}.webp`];
  const crop = cropFace ? faces[id] : undefined;
  const bust = (): void => {
    node.classList.remove("is-face");
    node.classList.add("is-bust");
    node.src = portraitUrl(id);
  };
  if (url && (!cropFace || crop)) {
    if (crop) {
      const [left, top, right, bottom] = crop;
      // The crop coordinates refer to the original 1536 × 2048 splash.
      node.style.setProperty("--face-scale", String(1536 / (right - left)));
      node.style.setProperty("--face-x", `${-50 * (left + right) / 1536}%`);
      node.style.setProperty("--face-y", `${-50 * (top + bottom) / 2048}%`);
      node.classList.add("is-face");
    }
    node.addEventListener("error", bust, { once: true });
    node.src = url;
  } else bust();
  node.draggable = false;
}
