import type { Point } from "@cyberlane/sim";
import type { CameraRig } from "../camera.ts";
import { el, setText, setValue } from "../hud/dom.ts";
import { clearOfTransients, type ScreenBounds } from "../hud/transientLayoutModel.ts";
import type { LaneMark } from "./laneGuideModel.ts";
import { laneGuidePlacement } from "./laneGuidePlacement.ts";
import "./laneGuide.css";

export class LaneGuide {
  readonly follow: HTMLElement;
  private readonly marker: HTMLElement;
  private readonly caption: HTMLElement;

  constructor(overlay: HTMLElement) {
    this.marker = el("div", "lane-guide", overlay);
    this.marker.hidden = true;
    el("span", "lane-guide-arrow", this.marker);
    this.caption = el("span", "lane-guide-caption", this.marker, "To lane");
    this.follow = el("div", "lane-guide-follow");
    this.follow.hidden = true;
  }

  draw(
    marks: readonly LaneMark[] | null, self: Point, camera: CameraRig, w: number, h: number, centerKey: string,
    occupied: () => readonly ScreenBounds[],
  ): boolean {
    const placement = marks?.length
      ? laneGuidePlacement(marks, self, w, h, (x, height, y) => camera.toScreen(x, height, y, w, h))
      : null;
    let ground = placement?.kind === "ground";
    if (placement?.kind === "ground") {
      setValue(this.marker, "--lane-x", `${Math.round(placement.x)}px`);
      setValue(this.marker, "--lane-y", `${Math.round(placement.y)}px`);
      setValue(this.marker, "--lane-angle", `${placement.angle.toFixed(3)}rad`);
      this.marker.hidden = false;
      ground = clearOfTransients(this.caption.getBoundingClientRect(), occupied());
    }
    this.marker.hidden = !ground;
    if (placement && !ground) setText(this.follow, `Hold ${centerKey} to follow the lane`);
    const wasHidden = this.follow.hidden;
    return this.follow.toggleAttribute("hidden", !placement || ground) !== wasHidden;
  }

  remove(): void {
    this.marker.remove();
    this.follow.hidden = true;
    this.follow.remove();
  }
}
