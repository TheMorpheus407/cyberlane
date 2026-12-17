import type { ProgramVisual } from "../../programs/visual.ts";
import { el, setValue } from "./dom.ts";
/** The line under the Uplink's card on its own slot. */
export const UPLINK_NOTE = "Every Operative has it from the start: not part of the build, not for sale, no price.";

/** A Program's card: name, summary, the generated lines and the key figures. Shared by bar, shop and scoreboard. */
export function fillTip(box: HTMLElement, v: ProgramVisual): void {
  box.replaceChildren();
  el("div", "ptip-name", box, v.info.name);
  el("div", "ptip-summary", box, v.desc.summary);
  const facts = el("div", "ptip-facts", box);
  for (const f of v.desc.facts) {
    const row = el("div", "ptip-fact", facts);
    el("span", "ptip-fact-label", row, f.label);
    el("span", "ptip-fact-value", row, f.value);
  }
  const lines = el("div", "ptip-lines", box);
  for (const l of v.desc.lines) {
    const row = el("div", "ptip-line", lines, l.text);
    setValue(row, "--program-depth", String(l.depth));
  }
}
