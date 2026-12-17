import type { Point } from "./pointer.ts";

/** What the cursor says on the field: a plain pointer, an enemy under it, or the attack-move waiting for its click. */
export type CursorMode = "none" | "attack" | "attackMove";

// While the pointer is locked, Firefox reports the point where the lock began as clientX/clientY of every mouse
// event, also of the ones constructed here; a minimap click then landed far up and left of the map. The drawn
// cursor's point travels beside each event instead.
const points = new WeakMap<Event, Point>();

/** Where a pointer event happened: the drawn cursor's point for the events it dispatched, else the event's own. */
export function eventPoint(event: MouseEvent): Point {
  return points.get(event) ?? { x: event.clientX, y: event.clientY };
}

export class VirtualPointer {
  private readonly cursor: HTMLSpanElement;
  private readonly tip: HTMLSpanElement;
  private hover: Element | null = null;
  private titled: Element | null = null;
  private tipTimer: number | undefined;
  private readonly presses = new Map<number, Element>();
  private drag: Element | null = null;
  private point: Point = { x: 0, y: 0 };

  private readonly root: HTMLElement;
  private readonly field: HTMLElement;

  constructor(root: HTMLElement, field: HTMLElement) {
    this.root = root;
    this.field = field;
    this.cursor = document.createElement("span");
    this.cursor.className = "match-cursor";
    this.cursor.hidden = true;
    this.cursor.setAttribute("aria-hidden", "true");
    this.tip = document.createElement("span");
    this.tip.className = "match-cursor-tip";
    this.tip.hidden = true;
    this.cursor.append(this.tip);
    root.append(this.cursor);
  }

  get onField(): boolean { return this.hover === this.field && !this.drag; }

  private init(extra: MouseEventInit = {}): PointerEventInit {
    return { clientX: this.point.x, clientY: this.point.y, pointerId: 1, isPrimary: true, pointerType: "mouse", ...extra };
  }

  private send(target: Element | null, type: string, extra: MouseEventInit): void {
    if (!target) return;
    const event = new PointerEvent(type, this.init(extra));
    points.set(event, this.point);
    target.dispatchEvent(event);
  }

  private path(node: Element | null): Set<Element> {
    const path = new Set<Element>();
    for (let item = node; item && item !== this.root; item = item.parentElement) path.add(item);
    return path;
  }

  private hoverTo(next: Element | null): void {
    if (this.hover === next) return;
    const departed = this.path(this.hover);
    const arrived = this.path(next);
    for (const el of departed) {
      if (arrived.has(el)) continue;
      el.removeAttribute("data-virtual-hover");
      el.dispatchEvent(new PointerEvent("pointerleave", this.init({ relatedTarget: next })));
    }
    for (const el of [...arrived].reverse()) {
      if (departed.has(el)) continue;
      el.setAttribute("data-virtual-hover", "");
      el.dispatchEvent(new PointerEvent("pointerenter", this.init({ relatedTarget: this.hover })));
    }
    this.hover = next;
    this.hoverTitle(next?.closest("[title]") ?? null);
  }

  private hoverTitle(target: Element | null): void {
    if (target === this.titled) return;
    this.titled = target;
    window.clearTimeout(this.tipTimer);
    this.tip.hidden = true;
    if (!target) return;
    this.tipTimer = window.setTimeout(() => {
      this.tip.textContent = target.getAttribute("title");
      this.tip.hidden = !this.tip.textContent;
    }, 650);
  }

  update(point: Point, buttons?: number): void {
    if (this.cursor.hidden || point.x !== this.point.x || point.y !== this.point.y) {
      this.cursor.style.transform = `translate(${point.x}px, ${point.y}px)`;
      this.cursor.classList.toggle("tip-left", point.x > window.innerWidth / 2);
      this.cursor.classList.toggle("tip-up", point.y > window.innerHeight / 2);
    }
    this.point = point;
    this.cursor.hidden = false;
    const element = document.elementFromPoint(point.x, point.y);
    this.hoverTo(element && this.root.contains(element) ? element : null);
    if (buttons !== undefined) {
      this.send(this.drag ?? this.hover, "pointermove", { bubbles: true, buttons });
    }
    this.cursor.classList.toggle("over-control", this.hover?.closest("button, .abar-slot, .minimap, summary, a, input, label") != null);
  }

  mode(mode: CursorMode): void {
    this.cursor.classList.toggle("attack", mode === "attack" && this.onField);
    this.cursor.classList.toggle("attack-move", mode === "attackMove" && this.onField);
  }

  down(event: PointerEvent): void {
    const hit = this.hover;
    if (!hit) return;
    this.presses.set(event.button, hit);
    if (event.button === 0) this.drag = hit.closest(".minimap");
    this.send(hit, "pointerdown", { bubbles: true, cancelable: true, button: event.button, buttons: event.buttons });
  }

  up(event: PointerEvent): void {
    const origin = this.presses.get(event.button);
    this.presses.delete(event.button);
    const hit = this.drag ?? this.hover;
    if (event.button === 0) this.drag = null;
    this.send(hit, "pointerup", { bubbles: true, cancelable: true, button: event.button, buttons: event.buttons });
    if (event.button !== 0 || !origin || !hit || origin === this.field) return;

    // A label or icon inside a button can change between press and release.
    const end = this.path(hit);
    const target = [...this.path(origin)].find((el) => end.has(el));
    target?.dispatchEvent(new MouseEvent("click", { ...this.init(), bubbles: true, cancelable: true, detail: 1 }));
  }

  wheel(event: WheelEvent): void {
    this.hover?.dispatchEvent(new WheelEvent("wheel", {
      ...this.init(), bubbles: true, cancelable: true, deltaX: event.deltaX, deltaY: event.deltaY, deltaMode: event.deltaMode,
    }));
  }

  clear(): void {
    this.drag?.dispatchEvent(new PointerEvent("pointercancel", this.init({ bubbles: true })));
    this.drag = null;
    this.presses.clear();
    this.hoverTo(null);
    this.cursor.hidden = true;
  }

  dispose(): void {
    this.clear();
    this.cursor.remove();
  }
}
