import { el } from "../hud/dom.ts";
import { icon } from "../hud/icons.ts";
import "./firstProgramGuide.css";

export class FirstProgramGuide {
  readonly label: HTMLElement;

  constructor(shopKey: string) {
    this.label = el("div", "first-program-guide hud-frame");
    this.label.hidden = true;
    this.label.append(icon("shop"), "Buy your first Program in base");
    el("kbd", "ui-key", this.label, shopKey);
  }

  draw(visible: boolean): void {
    this.label.toggleAttribute("hidden", !visible);
  }
}
