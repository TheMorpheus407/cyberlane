// A small stand-in for the DOM, enough for HUD parts that only create elements, set classes, texts, styles and
// attributes, and listen to events (the action bar). Not a browser: no layout, no CSS, no selectors. Tests find
// elements by class with `byClass`.

type Listener = (e: unknown) => void;

export class FakeElement {
  readonly tagName: string;
  children: FakeElement[] = [];
  parentElement: FakeElement | null = null;
  className = "";
  readonly style = new FakeStyle();
  readonly dataset: Record<string, string> = {};
  readonly attributes = new Map<string, string>();
  readonly listeners = new Map<string, Listener[]>();
  draggable = false;
  alt = "";
  title = "";
  disabled = false;
  tabIndex = 0;
  private text = "";

  constructor(tag: string) {
    this.tagName = tag.toUpperCase();
  }

  get classList(): { add(c: string): void; remove(c: string): void; contains(c: string): boolean; toggle(c: string, force?: boolean): boolean } {
    const list = (): string[] => this.className.split(/\s+/).filter((x) => x.length > 0);
    const set = (xs: string[]): void => void (this.className = xs.join(" "));
    return {
      add: (c) => set(list().includes(c) ? list() : [...list(), c]),
      remove: (c) => set(list().filter((x) => x !== c)),
      contains: (c) => list().includes(c),
      toggle: (c, force) => {
        const on = force ?? !list().includes(c);
        set(on ? (list().includes(c) ? list() : [...list(), c]) : list().filter((x) => x !== c));
        return on;
      },
    };
  }

  get textContent(): string {
    return this.text + this.children.map((c) => c.textContent).join("");
  }

  set textContent(v: string | null) {
    this.children = [];
    this.text = v ?? "";
  }

  get src(): string {
    return this.attributes.get("src") ?? "";
  }

  set src(v: string) {
    this.attributes.set("src", v);
  }

  setAttribute(name: string, value: string): void {
    this.attributes.set(name, String(value));
  }

  getAttribute(name: string): string | null {
    return this.attributes.get(name) ?? null;
  }

  removeAttribute(name: string): void {
    this.attributes.delete(name);
  }

  appendChild<T extends FakeElement>(c: T): T {
    c.remove();
    c.parentElement = this;
    this.children.push(c);
    return c;
  }

  append(...nodes: (FakeElement | string)[]): void {
    for (const n of nodes) this.appendChild(typeof n === "string" ? textNode(n) : n);
  }

  replaceChildren(...nodes: FakeElement[]): void {
    for (const c of this.children) c.parentElement = null;
    this.children = [];
    this.text = "";
    for (const n of nodes) this.appendChild(n);
  }

  remove(): void {
    const p = this.parentElement;
    if (!p) return;
    p.children = p.children.filter((c) => c !== this);
    this.parentElement = null;
  }

  addEventListener(type: string, fn: Listener): void {
    const list = this.listeners.get(type) ?? [];
    list.push(fn);
    this.listeners.set(type, list);
  }

  removeEventListener(type: string, fn: Listener): void {
    this.listeners.set(type, (this.listeners.get(type) ?? []).filter((f) => f !== fn));
  }

  /** Calls the listeners of an event type with a minimal event object. */
  dispatch(type: string): void {
    const ev = { type, target: this, preventDefault: () => undefined, stopPropagation: () => undefined };
    for (const fn of this.listeners.get(type) ?? []) fn(ev);
  }
}

class FakeStyle {
  filter = "";
  private readonly values = new Map<string, string>();

  setProperty(name: string, value: string): void {
    this.values.set(name, value);
  }

  getPropertyValue(name: string): string {
    return this.values.get(name) ?? "";
  }
}

function textNode(text: string): FakeElement {
  const n = new FakeElement("#text");
  n.textContent = text;
  return n;
}

/** Installs the stand-in as `document` (each test file runs in its own process, so nothing leaks). */
export function installFakeDom(): void {
  (globalThis as unknown as { document: unknown }).document = {
    createElement: (tag: string) => new FakeElement(tag),
    createTextNode: (text: string) => textNode(text),
  };
}

/** Every element under `root` (itself included) that has the class `cls`, in tree order. */
export function byClass(root: FakeElement, cls: string): FakeElement[] {
  const out: FakeElement[] = [];
  const walk = (e: FakeElement): void => {
    if (e.classList.contains(cls)) out.push(e);
    for (const c of e.children) walk(c);
  };
  walk(root);
  return out;
}
