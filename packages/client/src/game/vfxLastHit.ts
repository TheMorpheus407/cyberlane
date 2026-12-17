import { el } from "./hud/dom.ts";
import "./vfxLastHit.css";

export class LastHitCreditView {
  private readonly root: HTMLElement;

  constructor(balance: HTMLElement) {
    this.root = el("span", "last-hit-credits", balance);
  }

  show(text: string): void {
    const reward = el("span", "last-hit-credit", this.root, text);
    reward.addEventListener("animationend", () => reward.remove(), { once: true });
  }
}
