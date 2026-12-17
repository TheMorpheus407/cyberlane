import type { PricedOffer } from "./characterModel.ts";

export function markSellLock(button: HTMLButtonElement, offer: PricedOffer): void {
  if (!offer.lockedSeconds) return;
  button.dataset.lockProgram = offer.id.split(":")[1];
  // A disabled native button cannot receive keyboard focus. Its wrapper owns the explanation.
  const focus = document.createElement("span");
  focus.className = "sell-lock";
  focus.tabIndex = 0;
  focus.dataset.focus = `lock-${button.dataset.focus ?? offer.id}`;
  button.replaceWith(focus);
  focus.append(button);
  focus.addEventListener("click", event => event.stopPropagation());
}

export function patchSellLocks(root: HTMLElement, locks: Record<string, number>): void {
  for (const btn of root.querySelectorAll<HTMLButtonElement>("[data-lock-program]")) {
    const seconds = locks[btn.dataset.lockProgram!];
    const text = `${seconds}s`;
    if (btn.textContent === text) continue;
    const reason = `Locked for ${text} after use`;
    btn.textContent = text;
    btn.title = reason;
    const wrap = btn.parentElement!;
    wrap.title = reason;
    wrap.setAttribute("aria-label", reason);
  }
}
