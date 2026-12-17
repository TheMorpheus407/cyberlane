import { el, setText } from "../hud/dom.ts";
import type { FirstCastGuideModel } from "./firstCastGuideModel.ts";
import "./firstCastGuide.css";

export class FirstCastGuide {
  readonly panel: HTMLElement;
  private readonly key: HTMLElement;

  constructor() {
    this.panel = el("div", "first-cast-guide hud-frame");
    this.panel.hidden = true;
    this.panel.append("Release ");
    this.key = el("kbd", "ui-key", this.panel);
    this.panel.append(" to cast");
  }

  draw(model: FirstCastGuideModel | null): void {
    this.panel.toggleAttribute("hidden", model === null);
    if (!model) return;
    setText(this.key, model.key);
    const column = String(model.column);
    if (this.panel.dataset.column !== column) this.panel.dataset.column = column;
  }
}
