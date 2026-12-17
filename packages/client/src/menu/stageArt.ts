import type { FigureId } from "@cyberlane/protocol";
import { FIGURE_CLOSE_URLS } from "../assets.ts";
import { loadSettings } from "../settings.ts";
import { operativeArt } from "./art.ts";
import { el } from "./dom.ts";
import { stageMode, stageSurfaceOf } from "./stageLayout.ts";

const scenes = import.meta.glob("../../../../art/ui/gen/stages/*.webp", {
  query: "?url", import: "default", eager: true,
}) as Record<string, string>;

// Each surface renders the stage painting (splash composition) by default. Live 3D close-LOD rendering stays
// behind the off-by-default `stage3d` setting so no 3D stage code or close GLB loads while it is off.
export function showCharacterStage(parent: HTMLElement, figure: FigureId): void {
  if (parent.firstElementChild) return;
  parent.dataset.stageFigure = figure;
  parent.dataset.stageMode = "art";

  const image = el("img", "stage-scene", parent);
  image.alt = "";
  image.draggable = false;
  const fallback = (): void => {
    image.className = "stage-fallback";
    operativeArt(image, figure);
  };
  const scene = scenes["../../../../art/ui/gen/stages/" + figure + ".webp"];
  if (!scene) fallback();
  else {
    image.addEventListener("error", fallback, { once: true });
    image.src = scene;
  }

  const surface = stageSurfaceOf(parent.classList);
  const enable3d = typeof window !== "undefined" && loadSettings().stage3d;
  if (stageMode(surface, Boolean(FIGURE_CLOSE_URLS[figure]), enable3d) === "3d") {
    void import("./stage3d.ts").then((m) => m.mountStage3d(parent, figure, surface, image));
  }
}
