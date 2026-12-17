// Non-overlapping hover/focus inspector panel showing one-sentence description and counterplay.
import { el } from "./elements.ts";
import type { InspectorData } from "./sheetTypes.ts";

export class SheetInspector {
  private readonly root: HTMLElement;
  private readonly title: HTMLElement;
  private readonly badge: HTMLElement;
  private readonly summary: HTMLElement;
  private readonly counter: HTMLElement;
  private hideTimer: number | null = null;

  constructor(parent: HTMLElement) {
    this.root = el("aside", "sheet-inspector", parent);
    this.root.setAttribute("aria-live", "polite");
    const head = el("div", "insp-head", this.root);
    this.title = el("strong", "insp-title", head);
    this.badge = el("span", "insp-badge ui-num", head);
    this.summary = el("p", "insp-summary", this.root);
    const counterRow = el("p", "insp-counter", this.root);
    el("span", "insp-counter-tag", counterRow, "Counterplay: ");
    this.counter = el("span", "", counterRow);
  }

  show(data: InspectorData): void {
    if (this.hideTimer !== null) {
      window.clearTimeout(this.hideTimer);
      this.hideTimer = null;
    }
    this.title.textContent = data.title;
    this.badge.textContent = data.badge;
    this.summary.textContent = data.summary;
    this.counter.textContent = data.counterplay;
    this.root.classList.toggle("on-left", data.side === "right");
    this.root.classList.toggle("on-right", data.side === "body");
    this.root.classList.add("visible");
  }

  scheduleHide(): void {
    if (this.hideTimer !== null) window.clearTimeout(this.hideTimer);
    this.hideTimer = window.setTimeout(() => {
      this.root.classList.remove("visible");
      this.hideTimer = null;
    }, 80);
  }

  hideNow(): void {
    if (this.hideTimer !== null) {
      window.clearTimeout(this.hideTimer);
      this.hideTimer = null;
    }
    this.root.classList.remove("visible");
  }
}
