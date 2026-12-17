// Draws what the player's own script drew (scripts/overlayModel.ts). Shapes go into the hologram layer as faint
// outlines without fill or pattern, in its ground bands under the game's warnings; the health bars are drawn
// over everything anyway. Texts go into a layer of the page under the HUD, as plain text without a box.
import "../ui/hud-scripts.css";
import type { ScreenAnchor } from "@cyberlane/script-host/draw";
import type { OverlayFrame } from "../scripts/overlayModel.ts";
import type { CameraRig } from "./camera.ts";
import type { Holograms } from "./holograms.ts";

const OPACITY = 0.5;
const ANCHORS: ScreenAnchor[] = ["top", "center", "bottom"];

export class ScriptOverlayView {
  private readonly layer: HTMLDivElement;
  private readonly anchors = new Map<ScreenAnchor, HTMLDivElement>();
  /** Texts on the map, reused from frame to frame. */
  private readonly free: HTMLDivElement[] = [];
  private screenText = "";

  constructor(parent: HTMLElement) {
    this.layer = document.createElement("div");
    this.layer.className = "script-overlay";
    for (const a of ANCHORS) {
      const box = document.createElement("div");
      box.className = `script-anchor at-${a}`;
      this.layer.append(box);
      this.anchors.set(a, box);
    }
    // First in the overlay: everything else the game puts there (numbers, name tags) comes over it.
    parent.prepend(this.layer);
  }

  ground(holo: Holograms, frame: OverlayFrame): void {
    for (const g of frame.ground) holo.draw(g.shape, { color: g.color, look: "none", opacity: OPACITY });
  }

  texts(frame: OverlayFrame, rig: CameraRig, width: number, height: number): void {
    const onScreen = frame.texts.filter((t) => t.screen !== null);
    const key = onScreen.map((t) => `${t.screen}|${t.color}|${t.text}`).join("\n");
    if (key !== this.screenText) {
      this.screenText = key;
      for (const [a, box] of this.anchors) box.replaceChildren(...onScreen.filter((t) => t.screen === a).map((t) => textNode(t.text, t.color)));
    }
    let used = 0;
    for (const t of frame.texts) {
      if (t.screen !== null) continue;
      const p = rig.toScreen(t.x, 0, t.y, width, height);
      if (!p.visible) continue;
      let node = this.free[used];
      if (!node) {
        node = textNode("", "");
        this.layer.append(node);
        this.free.push(node);
      }
      used++;
      if (node.textContent !== t.text) node.textContent = t.text;
      node.style.setProperty("--draw", t.color);
      node.style.transform = `translate(${p.x.toFixed(1)}px,${p.y.toFixed(1)}px) translate(-50%,-50%)`;
      node.hidden = false;
    }
    for (let i = used; i < this.free.length; i++) this.free[i].hidden = true;
  }

  dispose(): void {
    this.layer.remove();
  }
}

function textNode(text: string, color: string): HTMLDivElement {
  const node = document.createElement("div");
  node.className = "script-text";
  node.textContent = text;
  if (color) node.style.setProperty("--draw", color);
  return node;
}
