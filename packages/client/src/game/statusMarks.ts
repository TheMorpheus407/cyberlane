// Status glyphs over health bars: a small DOM layer drawn in immediate mode like the holograms. Each frame the game
// calls begin(), mark() with a screen point and the unit's status kinds, then end(). Every kind is a tiny inline SVG
// of our own design (about 12 px); hostile effects sit on a red-tinted backing, helpful ones on a dark one. Rows and
// glyphs are pooled DOM nodes: a glyph is only rebuilt when its kind changes, unused nodes are hidden, not removed.
const SVG_NS = "http://www.w3.org/2000/svg";
const HOSTILE = new Set([
  "slow",
  "stun",
  "root",
  "airborne",
  "silence",
  "vulnerable",
  "debuff",
  "dot",
  "reveal",
  "taunt",
  "forced_attack",
  "commandeer",
  "fear",
  "charm",
  "blind",
  "disarm",
  "sleep",
  "suppress",
  "ground",
  "tether",
  "polymorph",
  "break",
  "heal_reduction",
  "echo",
  "stick",
  "time_stop",
]);

/** One glyph: SVG child elements over a 12 x 12 view box, stroked in currentColor unless they set a fill. */
type Part = [tag: string, attrs: Record<string, string>];
const STROKE = { fill: "none", stroke: "currentColor", "stroke-width": "1.5", "stroke-linecap": "round", "stroke-linejoin": "round" };
const FILL = { fill: "currentColor", stroke: "none" };

const GLYPHS: Record<string, Part[]> = {
  // Two chevrons pointing down: slowed.
  slow: [
    ["path", { ...STROKE, d: "M3 2.5 6 5.2 9 2.5M3 6.8 6 9.5 9 6.8" }],
  ],
  // Two chevrons pointing forward: haste.
  haste: [
    ["path", { ...STROKE, d: "M2.5 3 5.5 6 2.5 9M6.5 3 9.5 6 6.5 9" }],
  ],
  // A four-point star that spins: stunned.
  stun: [
    ["path", { ...FILL, d: "M6 0.8 7.2 4.8 11.2 6 7.2 7.2 6 11.2 4.8 7.2 0.8 6 4.8 4.8Z" }],
  ],
  // Two chain links: rooted.
  root: [
    ["rect", { ...STROKE, x: "1.2", y: "4.2", width: "6", height: "3.6", rx: "1.8", transform: "rotate(-35 4.2 6)" }],
    ["rect", { ...STROKE, x: "4.8", y: "4.2", width: "6", height: "3.6", rx: "1.8", transform: "rotate(-35 7.8 6)" }],
  ],
  // An arrow lifting off a ground line: airborne.
  airborne: [
    ["path", { ...STROKE, d: "M6 8.2V1.8M3.2 4.5 6 1.8 8.8 4.5" }],
    ["path", { ...STROKE, d: "M2.5 10.6H9.5", "stroke-dasharray": "1.6 1.2" }],
  ],
  // A struck-through circle: silenced, no Program casts.
  silence: [
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "4.2" }],
    ["path", { ...STROKE, d: "M3.1 8.9 8.9 3.1" }],
  ],
  // A shield split by a crack: takes more damage.
  vulnerable: [
    ["path", { ...STROKE, d: "M6 1.3 10 2.8V6C10 8.4 8.2 9.9 6 10.9 3.8 9.9 2 8.4 2 6V2.8Z" }],
    ["path", { ...STROKE, d: "M6.8 2.6 5 5.4 7 6.4 5.4 9.4" }],
  ],
  buff: [["path", { ...FILL, d: "M6 1.8 10.4 9.6H1.6Z" }]],
  debuff: [["path", { ...FILL, d: "M6 10.2 10.4 2.4H1.6Z" }]],
  shield: [["path", { ...STROKE, d: "M6 1.3 10 2.8V6C10 8.4 8.2 9.9 6 10.9 3.8 9.9 2 8.4 2 6V2.8Z" }]],
  // A drop: damage over time.
  dot: [["path", { ...FILL, d: "M6 1.2C7.9 4 9.3 5.7 9.3 7.6A3.3 3.3 0 0 1 2.7 7.6C2.7 5.7 4.1 4 6 1.2Z" }]],
  // A cross: healing over time.
  hot: [["path", { ...STROKE, "stroke-width": "2.2", "stroke-linecap": "butt", d: "M6 2V10M2 6H10" }]],
  // Three stacked plates: stacks.
  stack: [["path", { ...STROKE, d: "M2.5 3.2H9.5M2.5 6H9.5M2.5 8.8H9.5" }]],
  // An eye: revealed.
  reveal: [
    ["path", { ...STROKE, d: "M1.2 6C2.6 3.6 4.2 2.6 6 2.6S9.4 3.6 10.8 6C9.4 8.4 7.8 9.4 6 9.4S2.6 8.4 1.2 6Z" }],
    ["circle", { ...FILL, cx: "6", cy: "6", r: "1.5" }],
  ],
  // A lightning bolt: empowered.
  empower: [["path", { ...FILL, d: "M7.2 0.8 2.6 6.8H5.8L4.8 11.2 9.4 5.2H6.2Z" }]],
  // Wave 1 protections: crisp readable placeholder glyphs.
  spell_shield: [
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "4.4" }],
    ["path", { ...STROKE, d: "M6 3.1 8.4 4.2V6.3C8.4 7.8 7.3 8.8 6 9.3 4.7 8.8 3.6 7.8 3.6 6.3V4.2Z" }],
  ],
  stasis: [
    ["rect", { ...STROKE, x: "2.2", y: "2.2", width: "7.6", height: "7.6", rx: "1" }],
    ["path", { ...STROKE, d: "M4.5 4.5H7.5M4.5 7.5H7.5M6 4.5V7.5" }],
  ],
  invulnerable: [
    ["path", { ...FILL, d: "M6 1.1 10.2 2.7V6C10.2 8.6 8.3 10.2 6 11.2 3.7 10.2 1.8 8.6 1.8 6V2.7Z" }],
  ],
  untargetable: [
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "4.1", "stroke-dasharray": "2 1.5" }],
  ],
  damage_reduction: [
    ["path", { ...STROKE, d: "M6 1.6 9.8 3V6.1C9.8 8.3 8.1 9.7 6 10.6 3.9 9.7 2.2 8.3 2.2 6.1V3Z" }],
    ["path", { ...STROKE, d: "M4 6H8" }],
  ],
  health_floor: [
    ["path", { ...STROKE, d: "M2 9.6H10" }],
    ["path", { ...STROKE, d: "M6 2.2V7.6M3.8 5.4 6 7.6 8.2 5.4" }],
  ],
  evasion: [
    ["path", { ...STROKE, d: "M2.5 9.2 6 2.6 9.5 9.2" }],
    ["path", { ...STROKE, d: "M3.8 6.8H8.2" }],
  ],
  cc_immune: [
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "4.2" }],
    ["path", { ...STROKE, d: "M3.8 6 5.4 7.7 8.4 4.4" }],
  ],
  // Wave 2 controls: crisp placeholder glyphs.
  taunt: [
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "4" }],
    ["path", { ...STROKE, d: "M6 1.5V3.5M6 8.5V10.5M1.5 6H3.5M8.5 6H10.5" }],
  ],
  forced_attack: [
    ["path", { ...STROKE, d: "M2.5 9.5 9.5 2.5M5.5 2.5H9.5V6.5" }],
    ["circle", { ...STROKE, cx: "3.4", cy: "8.6", r: "1.6" }],
  ],
  commandeer: [
    ["path", { ...STROKE, d: "M2.2 8.5 3.6 3.5 6 6.2 8.4 3.5 9.8 8.5Z" }],
  ],
  fear: [
    ["path", { ...STROKE, d: "M6 2.2V7.2" }],
    ["circle", { ...FILL, cx: "6", cy: "9.5", r: "1" }],
  ],
  charm: [
    ["path", { ...FILL, d: "M6 9.8C3.2 7.6 1.8 6 1.8 4.4A2.2 2.2 0 0 1 6 3.5A2.2 2.2 0 0 1 10.2 4.4C10.2 6 8.8 7.6 6 9.8Z" }],
  ],
  blind: [
    ["path", { ...STROKE, d: "M1.5 6C2.8 3.9 4.3 3 6 3S9.2 3.9 10.5 6" }],
    ["path", { ...STROKE, d: "M2.5 9.5 9.5 2.5" }],
  ],
  disarm: [
    ["path", { ...STROKE, d: "M3 9 9 3M7 3H9V5M2.5 2.5 9.5 9.5" }],
  ],
  sleep: [
    ["path", { ...STROKE, d: "M3 3.2H7.2L3 7.5H7.2M7.8 6.5H10.2L7.8 9.2H10.2" }],
  ],
  suppress: [
    ["rect", { ...STROKE, x: "2", y: "2", width: "8", height: "8" }],
    ["path", { ...STROKE, d: "M2.5 2.5 9.5 9.5M9.5 2.5 2.5 9.5" }],
  ],
  ground: [
    ["path", { ...STROKE, d: "M6 1.8V8.2M3.4 5.8 6 8.2 8.6 5.8M2 10.4H10" }],
  ],
  tether: [
    ["circle", { ...STROKE, cx: "3.2", cy: "6", r: "1.8" }],
    ["circle", { ...STROKE, cx: "8.8", cy: "6", r: "1.8" }],
    ["path", { ...STROKE, d: "M5 6H7" }],
  ],
  polymorph: [
    ["path", { ...STROKE, d: "M6 1.8 10 6 6 10.2 2 6Z" }],
    ["circle", { ...FILL, cx: "6", cy: "6", r: "1.2" }],
  ],
  break: [
    ["path", { ...STROKE, d: "M3 2.5 6 5.5 4.2 7.2 8.5 10" }],
    ["path", { ...STROKE, d: "M8.8 2.5 7 4.3" }],
  ],
  // Wave 3 damage & hit marks.
  heal_reduction: [
    ["path", { ...STROKE, d: "M6 2.2V9.8M2.2 6H9.8" }],
    ["path", { ...STROKE, d: "M2.2 9.8 9.8 2.2" }],
  ],
  echo: [
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "4.3", "stroke-dasharray": "2 1.4" }],
    ["circle", { ...FILL, cx: "6", cy: "6", r: "1.6" }],
  ],
  stick: [
    ["circle", { ...FILL, cx: "6", cy: "6.6", r: "3.1" }],
    ["path", { ...STROKE, d: "M6 3.5V1.6M7.6 2.2 9.2 1.4" }],
  ],
  // An eye drawn with a dashed lid and a stroke through it: hidden from the enemy (concealment, not a status).
  hidden: [
    ["path", { ...STROKE, d: "M1.2 6C2.6 3.6 4.2 2.6 6 2.6S9.4 3.6 10.8 6", "stroke-dasharray": "1.6 1.2" }],
    ["path", { ...STROKE, d: "M1.2 6C2.6 8.4 4.2 9.4 6 9.4S9.4 8.4 10.8 6" }],
    ["path", { ...STROKE, d: "M2.4 10.2 9.6 1.8" }],
  ],
  // Wave 5 stealth & vision marks.
  stealth: [
    ["path", { ...STROKE, d: "M3 9.5C3 5.5 4.2 2.5 6 2.5S9 5.5 9 9.5", "stroke-dasharray": "1.6 1.4" }],
  ],
  camouflage: [
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "4", "stroke-dasharray": "2 1.8" }],
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "1.6" }],
  ],
  true_sight: [
    ["path", { ...STROKE, d: "M1.2 6C2.6 3.4 4.2 2.4 6 2.4S9.4 3.4 10.8 6C9.4 8.6 7.8 9.6 6 9.6S2.6 8.6 1.2 6Z" }],
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "1.8" }],
  ],
  disguise: [
    ["rect", { ...STROKE, x: "2.2", y: "3", width: "7.6", height: "6", rx: "1.5" }],
    ["circle", { ...FILL, cx: "4.5", cy: "6", r: "0.9" }],
    ["circle", { ...FILL, cx: "7.5", cy: "6", r: "0.9" }],
  ],
  // Wave 6 mobility marks.
  terrain_pass: [
    ["path", { ...STROKE, d: "M6 1.5V10.5", "stroke-dasharray": "1.6 1.2" }],
    ["path", { ...STROKE, d: "M2.5 6H9.5M7 3.8 9.5 6 7 8.2" }],
  ],
  return_anchor: [
    ["path", { ...STROKE, d: "M9.5 6A3.5 3.5 0 1 1 6 2.5" }],
    ["path", { ...STROKE, d: "M4.4 1.3 6 2.5 4.6 4" }],
  ],
  // Wave 8 signature marks.
  revive: [
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "4.2" }],
    ["path", { ...STROKE, d: "M6 3.2V8.8M3.4 6H8.6" }],
  ],
  reviving: [
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "4.4", "stroke-dasharray": "2 1.2" }],
    ["path", { ...FILL, d: "M6 2.5 8.5 8.8H3.5Z" }],
  ],
  time_stop: [
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "4.4" }],
    ["path", { ...STROKE, d: "M6 3V6.2L8.4 7.5" }],
  ],
};

interface Glyph {
  el: HTMLSpanElement;
  kind: string;
  shown: boolean;
}

interface Row {
  el: HTMLDivElement;
  glyphs: Glyph[];
  shown: boolean;
}

export class StatusMarks {
  private readonly root: HTMLDivElement;
  private readonly rows: Row[] = [];
  private readonly templates = new Map<string, SVGSVGElement>();
  private used = 0;

  constructor(overlay: HTMLElement) {
    const doc = overlay.ownerDocument;
    this.root = doc.createElement("div");
    this.root.className = "sm-layer";
    overlay.appendChild(this.root);
  }

  begin(): void {
    this.used = 0;
  }

  /**
   * Glyphs centred above a screen point (CSS pixels), e.g. just above a health bar. `buffs` (M5): the camp buffs the
   * unit holds, each a cool-white badge whose ring shows the share of the buff's time that is left; they come first.
   */
  mark(screenX: number, screenY: number, kinds: string[], buffs: readonly BuffMark[] = []): void {
    const n = buffs.length + kinds.length;
    if (n === 0 || !Number.isFinite(screenX) || !Number.isFinite(screenY)) return;
    if (this.used === this.rows.length) this.rows.push(this.makeRow());
    const row = this.rows[this.used++];
    if (!row.shown) {
      row.el.style.display = "";
      row.shown = true;
    }
    row.el.style.transform = `translate(${screenX.toFixed(1)}px, ${screenY.toFixed(1)}px) translate(-50%, -100%)`;
    for (let i = 0; i < n; i++) {
      if (i === row.glyphs.length) row.glyphs.push(this.makeGlyph(row));
      const g = row.glyphs[i];
      const b = i < buffs.length ? buffs[i] : null;
      const kind = b ? `buff:${b.name}` : kinds[i - buffs.length];
      if (g.kind !== kind) this.setKind(g, kind);
      if (b) {
        const p = `${Math.round(Math.max(0, Math.min(1, b.left)) * 100)}%`;
        if (g.el.style.getPropertyValue("--p") !== p) g.el.style.setProperty("--p", p);
        const low = b.left < 0.12;
        if (g.el.classList.contains("sm-low") !== low) g.el.classList.toggle("sm-low", low);
      }
      if (!g.shown) {
        g.el.style.display = "";
        g.shown = true;
      }
    }
    for (let i = n; i < row.glyphs.length; i++) {
      const g = row.glyphs[i];
      if (g.shown) {
        g.el.style.display = "none";
        g.shown = false;
      }
    }
  }

  end(): void {
    for (let i = this.used; i < this.rows.length; i++) {
      const row = this.rows[i];
      if (row.shown) {
        row.el.style.display = "none";
        row.shown = false;
      }
    }
  }

  dispose(): void {
    this.root.remove();
    this.rows.length = 0;
    this.templates.clear();
  }

  private makeRow(): Row {
    const el = this.root.ownerDocument.createElement("div");
    el.className = "sm-row";
    this.root.appendChild(el);
    return { el, glyphs: [], shown: true };
  }

  private makeGlyph(row: Row): Glyph {
    const el = this.root.ownerDocument.createElement("span");
    row.el.appendChild(el);
    return { el, kind: "", shown: true };
  }

  private setKind(g: Glyph, kind: string): void {
    g.kind = kind;
    if (kind.startsWith("buff:")) {
      const name = kind.slice(5);
      g.el.className = `sm-g sm-buff sm-b-${name.toLowerCase().replace(/[^a-z]/g, "")}`;
      g.el.title = name;
      const svg = buffSvg(this.root.ownerDocument, name);
      if (svg) g.el.replaceChildren(svg);
      else g.el.textContent = name.slice(0, 1);
      return;
    }
    // Kind classes carry their own prefix so that no status kind can collide with a layout class.
    g.el.className = `sm-g sm-k-${kind.replace(/[^a-z]/g, "")}${HOSTILE.has(kind) ? " sm-hostile" : ""}`;
    g.el.style.removeProperty("--p");
    g.el.title = kind;
    const tpl = this.template(kind);
    if (tpl) g.el.replaceChildren(tpl.cloneNode(true));
    else g.el.textContent = kind.slice(0, 1).toUpperCase();
  }

  private template(kind: string): SVGSVGElement | null {
    const cached = this.templates.get(kind);
    if (cached) return cached;
    const parts = Object.hasOwn(GLYPHS, kind) ? GLYPHS[kind] : undefined;
    if (!parts) return null;
    const svg = svgOf(this.root.ownerDocument, parts);
    this.templates.set(kind, svg);
    return svg;
  }
}

/** A camp buff over a health bar: its name and the share of its time that is left. */
export interface BuffMark {
  name: string;
  left: number;
}

/**
 * The three camp buffs as glyphs of our own design, cool white (neutral, never a team colour), shaped after the
 * kit's pickup tokens: ESCORT two discs on an orbit around a core, BITE a jaw of fangs, OVERCLOCK a gauge pushed
 * past its mark.
 */
const BUFF_GLYPHS: Record<string, Part[]> = {
  ESCORT: [
    ["circle", { ...STROKE, cx: "6", cy: "6", r: "4.1", "stroke-width": "0.9", "stroke-dasharray": "1.3 1.5" }],
    ["circle", { ...FILL, cx: "6", cy: "6", r: "1.15" }],
    ["circle", { ...FILL, cx: "2.6", cy: "3.6", r: "1.7" }],
    ["circle", { ...FILL, cx: "9.4", cy: "8.4", r: "1.7" }],
  ],
  BITE: [
    ["path", { ...FILL, d: "M1.4 2H10.6L9.2 6.2 7.7 3.4 6 6.9 4.3 3.4 2.8 6.2Z" }],
    ["path", { ...FILL, d: "M2.3 10.4H9.7L8.6 7.6 7.3 9.2 6 7.3 4.7 9.2 3.4 7.6Z" }],
  ],
  OVERCLOCK: [
    ["path", { ...STROKE, d: "M2 9A4.4 4.4 0 1 1 10 9" }],
    ["path", { ...STROKE, "stroke-width": "1.7", d: "M6 7.6 9.3 3.7" }],
    ["circle", { ...FILL, cx: "6", cy: "7.6", r: "1.2" }],
    ["path", { ...STROKE, "stroke-width": "1.1", d: "M8.9 1.6 10.4 3.1" }],
  ],
};

function svgOf(doc: Document, parts: Part[]): SVGSVGElement {
  const svg = doc.createElementNS(SVG_NS, "svg");
  svg.setAttribute("viewBox", "0 0 12 12");
  svg.setAttribute("aria-hidden", "true");
  for (const [tag, attrs] of parts) {
    const el = doc.createElementNS(SVG_NS, tag);
    for (const name in attrs) el.setAttribute(name, attrs[name]);
    svg.appendChild(el);
  }
  return svg;
}

/** The glyph of a camp buff as an inline SVG (badges, the HUD, labels), or null for an unknown name. */
export function buffSvg(doc: Document, name: string): SVGSVGElement | null {
  const parts = Object.hasOwn(BUFF_GLYPHS, name) ? BUFF_GLYPHS[name] : undefined;
  return parts ? svgOf(doc, parts) : null;
}
