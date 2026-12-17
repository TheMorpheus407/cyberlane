import type { FigureId } from "@cyberlane/protocol";
import { showCharacterStage } from "./stageArt.ts";
import { operativeArt } from "./art.ts";
import { button, el } from "./dom.ts";
import type { OperativeView } from "./operativeModel.ts";

function voice(parent: HTMLElement, id: FigureId, name: string, preview: (id: FigureId) => void, featured = false): void {
  const node = button(parent, featured ? "▶  Preview voice" : "▶", () => preview(id), "figure-voice");
  node.title = `Preview ${name}’s voice`;
  node.setAttribute("aria-label", node.title);
}

export function renderOperatives(
  parent: HTMLElement, vm: OperativeView, pick: (id: FigureId) => void, preview: (id: FigureId) => void,
  title: string, description?: string,
): void {
  const picker = el("section", "lobby-figures", parent);
  el("h2", "menu-section-title", picker, title);
  if (description) el("p", "figure-choice-note", picker, description);
  const lineup = el("div", "figure-lineup", picker);
  const grid = el("div", "figure-grid", lineup);
  for (const card of vm.cards) {
    const frame = el("div", "figure-card", grid);
    const tile = button(frame, "", () => pick(card.id), `figure-tile${card.selected ? " chosen" : ""}`);
    tile.dataset.figure = card.id;
    tile.disabled = vm.disabled;
    tile.setAttribute("aria-pressed", String(card.selected));
    tile.title = [card.line, ...card.others.map(seat => seat.name)].join(" · ");
    const image = el("img", "figure-portrait", tile);
    image.alt = "";
    operativeArt(image, card.id);
    const caption = el("span", "figure-caption", tile);
    el("span", "figure-name", caption, card.name);
    if (card.others.length) {
      const marks = el("span", "figure-seats", tile);
      for (const seat of card.others) el("span", `figure-seat-mark team-${seat.team}${seat.human ? " human" : ""}`, marks);
    }
    voice(frame, card.id, card.name, preview);
  }
  const active = vm.featured;
  const feature = el("article", "figure-feature", lineup);
  showCharacterStage(el("div", "figure-scene", feature), active.id);
  const caption = el("div", "figure-feature-copy", feature);
  el("span", "menu-kicker", caption, active.selected ? "Selected operative" : "Operative preview");
  el("h3", "", caption, active.name);
  el("p", "", caption, active.line);
  voice(caption, active.id, active.name, preview, true);
}
