export function el<K extends keyof HTMLElementTagNameMap>(tag: K, cls?: string, parent?: HTMLElement, text?: string): HTMLElementTagNameMap[K] {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (text !== undefined) e.textContent = text;
  if (parent) parent.appendChild(e);
  return e;
}

export function button(cls: string, parent: HTMLElement, text: string, title?: string): HTMLButtonElement {
  const b = el("button", cls, parent, text);
  b.type = "button";
  if (title) b.title = title;
  return b;
}
