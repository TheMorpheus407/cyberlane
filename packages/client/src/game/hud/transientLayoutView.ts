import "../../ui/hud-transients.css";
import { clearHeader } from "./noticeClearance.ts";
import { el } from "./dom.ts";
import {
  layoutTransients, transientSlots, transientStacks,
  type ScreenBounds, type TransientItem, type TransientSurface,
} from "./transientLayoutModel.ts";

export class TransientLayoutView {
  private readonly rows = new Map<TransientItem, HTMLElement>();
  private readonly itemBits = new Map<TransientItem, number>();
  private readonly sources: { item: TransientItem; bit: number; active: () => boolean }[] = [];
  private readonly availableScratch = new Set<TransientItem>();
  private readonly matchSpeech: HTMLElement;
  private readonly resultSpeech: HTMLElement;
  private surface: TransientSurface = "match";
  private lastMask = -1;
  private lastSurface: TransientSurface | null = null;

  readonly fixedBounds: ScreenBounds[] = [];
  private headerBounds: ScreenBounds | null = null;
  private readonly headerSize: ResizeObserver;

  constructor(root: HTMLElement, header: HTMLElement, programs: HTMLElement) {
    let nextBit = 1;
    for (const stack of transientStacks) {
      const parent = stack === "upper" ? header : stack === "lower" ? programs : root;
      const section = el("div", `transient-stack transient-${stack}`, parent);
      for (const [name, slot] of Object.entries<readonly TransientItem[]>(transientSlots[stack])) {
        const band = el("div", "transient-band", section);
        band.dataset.slot = name;
        for (const item of slot) {
          const row = el("div", "transient-row", band);
          row.hidden = true;
          this.rows.set(item, row);
          this.itemBits.set(item, nextBit);
          nextBit <<= 1;
        }
      }
    }
    const strip = header.querySelector<HTMLElement>(".hud-top")!;
    const stack = header.querySelector<HTMLElement>(".transient-upper")!;
    this.headerSize = new ResizeObserver(() => {
      this.fixedBounds.length = 0;
      for (const widget of Array.from(root.querySelectorAll(".hud-top,.hud-tools,.hud-operative,.hud-map-dock,.abar,.transient-upper"))) {
        const rect = widget.getBoundingClientRect();
        if (rect.width && rect.height) this.fixedBounds.push(rect);
      }
      const a = strip.getBoundingClientRect(), b = stack.getBoundingClientRect();
      this.headerBounds = {left: b.width ? Math.min(a.left,b.left) : a.left, right: Math.max(a.right,b.right),
        top: a.top, bottom: Math.max(a.bottom,b.bottom)};
    });
    this.headerSize.observe(strip);
    this.headerSize.observe(stack);
    this.headerSize.observe(root);
    queueMicrotask(() => {
      for (const widget of Array.from(root.querySelectorAll(".hud-tools,.hud-operative,.hud-map-dock,.abar"))) this.headerSize.observe(widget);
    });
    this.matchSpeech = this.row("captions").parentElement!;
    this.resultSpeech = el("div", "transient-stack transient-result", root);
  }

  mount(item: TransientItem, node: HTMLElement, active = () => !node.hidden): void {
    this.row(item).appendChild(node);
    const bit = this.itemBits.get(item) ?? 0;
    const fn = item.endsWith("Cues")
      ? () => {
          // Lock persists in the threat row for the entire acquisition. The edge producer
          // also emits a short receipt on that same transition.
          for (let i = node.children.length - 1; i >= 0; i--) {
            const cue = node.children[i];
            if (cue.textContent === "TOWER LOCK") cue.remove();
          }
          return active();
        }
      : active;
    const existing = this.sources.findIndex((s) => s.item === item);
    if (existing >= 0) this.sources[existing] = { item, bit, active: fn };
    else this.sources.push({ item, bit, active: fn });
    this.lastMask = -1;
  }

  sync(surface: TransientSurface): void {
    if (this.surface !== surface) {
      const speech = this.row("captions");
      if (surface === "result") this.resultSpeech.appendChild(speech);
      else if (this.surface === "result") this.matchSpeech.appendChild(speech);
      this.surface = surface;
    }

    let mask = 0;
    for (let i = 0; i < this.sources.length; i++) {
      const s = this.sources[i];
      if (s.active()) mask |= s.bit;
    }
    if (mask === this.lastMask && surface === this.lastSurface) return;
    this.lastMask = mask;
    this.lastSurface = surface;

    const available = this.availableScratch;
    available.clear();
    for (let i = 0; i < this.sources.length; i++) {
      const s = this.sources[i];
      if ((mask & s.bit) !== 0) available.add(s.item);
    }
    const visible = layoutTransients(available, surface);
    for (const [item, row] of this.rows) {
      const hide = !visible.has(item);
      if (row.hidden !== hide) row.hidden = hide;
    }
  }

  clearHeader(x: number, y: number, halfWidth: number, height: number): number {
    return clearHeader(x,y,halfWidth,height,this.headerBounds);
  }

  dispose(): void { this.headerSize.disconnect(); }

  occupiedBounds(): ScreenBounds[] {
    // The lane marker can stay at its world position whenever it clears the active HUD pixels.
    return [...this.rows.entries()].flatMap(([item, row]) => {
      if (row.hidden || item === "followLane") return [];
      return Array.from(row.children, (node) => node.getBoundingClientRect());
    });
  }

  private row(item: TransientItem): HTMLElement {
    return this.rows.get(item)!;
  }
}
