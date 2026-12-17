import type { CameraRig } from "../camera.ts";
import { el } from "../hud/dom.ts";
import type { Point } from "../pointer.ts";
import "./moveGuide.css";

export class MoveGuide {
  readonly label: HTMLElement;

  constructor() {
    this.label = el("div", "move-guide");
    el("strong", "move-guide-input", this.label, "Right-click");
    this.label.append(" the ground to move");
    this.label.hidden = true;
  }

  draw(anchor: Point | null, camera: CameraRig, width: number, height: number): void {
    const p = anchor && camera.toScreen(anchor.x, 0, anchor.y, width, height);
    this.label.hidden = !p || !p.visible || p.x < 0 || p.x > width || p.y < 0 || p.y > height;
  }

  remove(): void {
    this.label.hidden = true;
    this.label.remove();
  }
}
