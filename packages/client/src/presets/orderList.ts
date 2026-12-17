// Draws the purchase order of a build order: one line per entry with its price and the running total. An entry
// that does not fit stays in the list with its reason; a repeat purchase from an older build order offers to be
// kept as a second copy.
import { button, el } from "../shop/elements.ts";
import type { OrderEntry } from "./orderModel.ts";

export function drawOrderList(list: HTMLElement, entries: readonly OrderEntry[], remove: (index: number) => void, confirm: (index: number) => void): void {
  const atEnd = list.scrollTop + list.clientHeight >= list.scrollHeight - 4;
  list.replaceChildren();
  if (entries.length === 0) {
    el("li", "preset-order-empty", list, "Nothing bought yet. Buy on the right, as in the match shop: the order of your clicks is the order of the purchases.");
    return;
  }
  entries.forEach((entry, index) => {
    const row = el("li", `preset-order-row${entry.problem ? " has-problem" : ""}${entry.furtherCopy ? " further-copy" : ""}`, list);
    el("span", "preset-order-index ui-num", row, String(index + 1));
    const text = el("span", "preset-order-text", row);
    el("b", "", text, entry.label);
    if (entry.detail) el("span", "preset-order-detail", text, entry.detail);
    if (entry.problem) el("span", "preset-order-problem", text, `Not bought: ${entry.problem}.`);
    el("span", "preset-order-cost ui-num", row, entry.problem ? "—" : entry.cost >= 0 ? `${entry.cost} CR` : `${-entry.cost} CR back`);
    el("span", "preset-order-sum ui-num", row, String(entry.total));
    if (entry.waiting) {
      const keep = button("preset-order-keep", text, "Keep as a second copy", "Keep this purchase: the match buys a second copy of the Program");
      keep.setAttribute("aria-label", `Keep entry ${index + 1} as a second copy`);
      keep.onclick = () => confirm(index);
    }
    const drop = button("preset-order-drop", row, "×", "Remove this entry");
    drop.setAttribute("aria-label", `Remove entry ${index + 1}: ${entry.label}`);
    drop.onclick = () => remove(index);
  });
  if (atEnd) list.scrollTop = list.scrollHeight;
}
