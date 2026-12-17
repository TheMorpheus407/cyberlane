export function el<K extends keyof HTMLElementTagNameMap>(tag: K, cls = "", parent?: HTMLElement, text?: string): HTMLElementTagNameMap[K] {
  const node = document.createElement(tag);
  if (cls) node.className = cls;
  if (text !== undefined) node.textContent = text;
  parent?.append(node);
  return node;
}

export function button(parent: HTMLElement, text: string, action: () => void, cls = ""): HTMLButtonElement {
  const node = el("button", cls, parent, text);
  node.type = "button";
  node.addEventListener("click", action);
  return node;
}

export function field(parent: HTMLElement, label: string): HTMLLabelElement {
  const node = el("label", "lobby-field", parent);
  el("span", "ui-label", node, label);
  return node;
}

export interface Option { value: string; label: string }

export function select(parent: HTMLElement, label: string, cls: string, options: readonly Option[], selected?: string): HTMLSelectElement {
  const node = el("select", cls, field(parent, label));
  setOptions(node, options, selected);
  return node;
}

export function setOptions(node: HTMLSelectElement, options: readonly Option[], selected?: string): void {
  node.replaceChildren();
  for (const { value, label } of options) {
    const option = el("option", "", node, label);
    option.value = value;
    option.selected = value === selected;
  }
}
