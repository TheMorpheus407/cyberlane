import type { RosterEntry } from "@cyberlane/protocol";
import { portraitUrl } from "../../assets.ts";
import { operativeArt } from "../../menu/art.ts";
import { el } from "./dom.ts";

export function portrait(parent: HTMLElement, figure: RosterEntry["figure"], cropFace = false): HTMLImageElement {
  const image = el("img", "hud-portrait", parent);
  image.alt = "";
  image.draggable = false;
  if (cropFace) operativeArt(image, figure, true);
  else image.src = portraitUrl(figure);
  return image;
}
