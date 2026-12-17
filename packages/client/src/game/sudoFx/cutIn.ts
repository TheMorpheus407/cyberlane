// The announcement of an ultimate (each figure with a kit brings its illustration and tag; SUDO's was the first): for a little over a second the arena dims toward its edges, a framed
// banner with her cut-in image slides in from the left, holds, and slides on out. The dim leaves the middle of the
// screen untouched, so the fight stays readable; other players never see any of it.
// With `ultimateCutIn` off or reduced motion on, a small still badge replaces the banner and nothing dims.

/** Whose announcement it is: the banner's illustration and the tag above the Program's name. */
export interface CutInLook {
  artUrl: () => string;
  tag: string;
  /** Which part of an illustration that is not banner-shaped the band shows (CSS `object-position`). */
  focus?: string;
  /** The figure's second colour for the plate's lower edge and the tag (CSS colour; SUDO's apricot when left out). */
  accent?: string;
  /** Shown when the Program has no name ("OVERRIDE" when left out). */
  fallbackTitle?: string;
  /** The figure's emblem beside the title, drawn as vector shapes (SUDO's turning spinner when left out). */
  glyph?: { draw: () => SVGSVGElement; spins: boolean };
  /** Rules of this look only, all under `.<className>`, which the banner's host wears while the look plays. */
  style?: { className: string; css: string };
}

const STYLE_ID = "sudo-ult-cutin-style";
/** Whole length of the announcement, ms; the banner is fully in after about a fifth of it. */
export const CUT_IN_MS = 1150;

const CSS = `
.sudo-cutin-host {
  position: absolute;
  inset: 0;
  pointer-events: none;
  overflow: hidden;
  z-index: 28;
}
.sudo-cutin-dim {
  position: absolute;
  inset: 0;
  opacity: 0;
  background: radial-gradient(ellipse 62% 58% at 50% 52%, rgba(6, 4, 14, 0) 55%, rgba(6, 4, 14, 0.62) 100%);
}
.sudo-cutin-dim.active {
  animation: sudoCutInDim ${CUT_IN_MS}ms ease-in-out forwards;
}
.sudo-cutin-band {
  position: absolute;
  left: 0;
  top: 11%;
  width: 520px;
  max-width: 38vw;
  min-width: 320px;
  height: 168px;
  opacity: 0;
  transform: translate3d(-110%, 0, 0);
  will-change: transform, opacity;
  /* The sheen leaves the plate to the right; without this it crossed the arena as a pale rectangle. */
  overflow: hidden;
  filter: drop-shadow(0 6px 18px rgba(6, 4, 14, 0.7));
}
.sudo-cutin-band.active {
  animation: sudoCutInSlide ${CUT_IN_MS}ms cubic-bezier(0.22, 0.9, 0.25, 1) forwards;
}
/* The frame: a slanted plate with a bright upper and a warm lower edge and a notch at the leading corner. */
.sudo-cutin-frame {
  position: absolute;
  inset: 0;
  clip-path: polygon(0 0, 93% 0, 100% 18%, 96% 100%, 0 100%);
  background: linear-gradient(180deg, var(--cutin-team, #ff4f9a) 0, var(--cutin-team, #ff4f9a) 3px, rgba(14, 10, 24, 0.97) 3px, rgba(30, 12, 32, 0.97) calc(100% - 3px), var(--cutin-accent, #ffb482) calc(100% - 3px));
}
.sudo-cutin-art {
  position: absolute;
  inset: 3px 0;
  width: 100%;
  height: calc(100% - 6px);
  object-fit: cover;
  object-position: 50% 40%;
  clip-path: polygon(0 0, 93% 0, 100% 18%, 96% 100%, 0 100%);
}
.sudo-cutin-band.active .sudo-cutin-art {
  animation: sudoCutInDrift ${CUT_IN_MS}ms linear forwards;
}
.sudo-cutin-sheen {
  position: absolute;
  inset: 3px 0;
  clip-path: polygon(0 0, 93% 0, 100% 18%, 96% 100%, 0 100%);
  background: linear-gradient(112deg, transparent 30%, rgba(255, 244, 224, 0.5) 48%, transparent 62%);
  transform: translateX(-120%);
  mix-blend-mode: screen;
}
.sudo-cutin-band.active .sudo-cutin-sheen {
  animation: sudoCutInSheen 520ms ease-out 180ms forwards;
}
.sudo-cutin-meta {
  position: absolute;
  left: 0;
  right: 8%;
  bottom: 3px;
  display: flex;
  align-items: center;
  gap: 12px;
  padding: 10px 18px 9px 16px;
  background: linear-gradient(90deg, rgba(10, 6, 20, 0.94) 0%, rgba(10, 6, 20, 0.82) 62%, rgba(10, 6, 20, 0) 100%);
}
.sudo-cutin-spin {
  width: 34px;
  height: 34px;
  flex: none;
  animation: sudoSpinnerTurn 0.65s linear infinite;
}
.sudo-cutin-spin.still {
  animation: none;
}
.sudo-cutin-tag {
  font: 800 13px/1 "Chakra Petch", "Space Grotesk", system-ui, sans-serif;
  letter-spacing: 0.2em;
  color: var(--cutin-accent, #ffb482);
  text-transform: uppercase;
}
.sudo-cutin-title {
  margin-top: 3px;
  font: 900 34px/1 "Chakra Petch", "Space Grotesk", system-ui, sans-serif;
  letter-spacing: 0.06em;
  color: #ffffff;
  text-transform: uppercase;
  text-shadow: 0 2px 0 rgba(8, 6, 14, 0.9), 0 0 14px var(--cutin-team, #ff4f9a);
}
.sudo-cutin-badge {
  position: absolute;
  left: 24px;
  top: 104px;
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 6px 14px;
  background: rgba(16, 13, 24, 0.88);
  border-left: 3px solid var(--cutin-team, #ff4f9a);
  border-right: 2px solid var(--cutin-accent, #ffb482);
  opacity: 0;
}
.sudo-cutin-badge .sudo-cutin-title {
  margin-top: 0;
  font-size: 14px;
}
.sudo-cutin-badge.active {
  animation: sudoCutInBadge 900ms ease-out forwards;
}
@keyframes sudoCutInSlide {
  0% { opacity: 0; transform: translate3d(-110%, 0, 0); }
  8% { opacity: 1; }
  20% { opacity: 1; transform: translate3d(0, 0, 0); }
  74% { opacity: 1; transform: translate3d(14px, 0, 0); }
  100% { opacity: 0; transform: translate3d(120px, 0, 0); }
}
@keyframes sudoCutInDrift {
  0% { transform: scale(1.12) translateX(-2%); }
  100% { transform: scale(1.04) translateX(1.5%); }
}
@keyframes sudoCutInDim {
  0% { opacity: 0; }
  18% { opacity: 1; }
  66% { opacity: 1; }
  100% { opacity: 0; }
}
@keyframes sudoCutInSheen {
  0% { transform: translateX(-110%); }
  100% { transform: translateX(130%); }
}
@keyframes sudoCutInBadge {
  0% { opacity: 0; }
  20% { opacity: 1; }
  80% { opacity: 1; }
  100% { opacity: 0; }
}
@keyframes sudoSpinnerTurn {
  from { transform: rotate(0deg); }
  to { transform: rotate(360deg); }
}
`;

const SVG_NS = "http://www.w3.org/2000/svg";
/** The eight spokes of her loading spinner, brightest first. */
const SPOKES: readonly [string, number][] = [
  ["#ffffff", 1],
  ["#ffb482", 1],
  ["#ff7fb5", 1],
  ["#ff4f9a", 1],
  ["#ff4f9a", 0.72],
  ["#ffb482", 0.56],
  ["#ffffff", 0.45],
  ["#ffb482", 0.82],
];

function spinnerGlyph(): SVGSVGElement {
  const svg = document.createElementNS(SVG_NS, "svg");
  svg.setAttribute("viewBox", "0 0 32 32");
  SPOKES.forEach(([stroke, opacity], i) => {
    const a = (i / SPOKES.length) * Math.PI * 2;
    const line = document.createElementNS(SVG_NS, "line");
    line.setAttribute("x1", String(16 + Math.sin(a) * 13));
    line.setAttribute("y1", String(16 - Math.cos(a) * 13));
    line.setAttribute("x2", String(16 + Math.sin(a) * 7.5));
    line.setAttribute("y2", String(16 - Math.cos(a) * 7.5));
    line.setAttribute("stroke", stroke);
    line.setAttribute("stroke-width", "3.2");
    line.setAttribute("stroke-linecap", "round");
    line.setAttribute("opacity", String(opacity));
    svg.appendChild(line);
  });
  return svg;
}

function div(className: string, text?: string): HTMLDivElement {
  const el = document.createElement("div");
  el.className = className;
  if (text !== undefined) el.textContent = text;
  return el;
}

export class SudoUltimateCutIn {
  private readonly host: HTMLDivElement;
  private readonly band: HTMLDivElement;
  private readonly dim: HTMLDivElement;
  private readonly badge: HTMLDivElement;
  private readonly title: HTMLDivElement;
  private readonly badgeTitle: HTMLDivElement;
  private readonly tag: HTMLDivElement;
  private readonly badgeTag: HTMLDivElement;
  private readonly spin: HTMLDivElement;
  private readonly arts = new Map<string, HTMLImageElement>();
  private readonly glyphs = new Map<string, SVGSVGElement>();
  private readonly looks: ReadonlyMap<string, CutInLook>;
  /** The class of the look's own rules the host wears now. */
  private worn: string | null = null;
  private lastAt = -Infinity;

  /** `looks`: the announcements of the figures in this match, by figure id. */
  constructor(parent: HTMLElement, looks: ReadonlyMap<string, CutInLook>) {
    this.looks = looks;
    if (!document.getElementById(STYLE_ID)) {
      const style = document.createElement("style");
      style.id = STYLE_ID;
      style.textContent = CSS;
      document.head.appendChild(style);
    }
    this.host = div("sudo-cutin-host");
    this.host.setAttribute("aria-hidden", "true");
    this.dim = div("sudo-cutin-dim");
    this.band = div("sudo-cutin-band");

    for (const [key, look] of looks) {
      const art = document.createElement("img");
      art.className = "sudo-cutin-art";
      art.src = look.artUrl();
      art.alt = "";
      art.decoding = "async";
      art.hidden = true;
      if (look.focus) art.style.objectPosition = look.focus;
      // Decoded at match start, so the first ultimate does not wait for the image.
      if (typeof art.decode === "function") art.decode().catch(() => {});
      this.arts.set(key, art);
      this.glyphs.set(key, look.glyph?.draw() ?? spinnerGlyph());
      const own = look.style;
      if (own && !document.getElementById(`${STYLE_ID}-${own.className}`)) {
        const style = document.createElement("style");
        style.id = `${STYLE_ID}-${own.className}`;
        style.textContent = own.css;
        document.head.appendChild(style);
      }
    }

    const meta = div("sudo-cutin-meta");
    this.spin = div("sudo-cutin-spin");
    const text = div("");
    this.title = div("sudo-cutin-title");
    this.tag = div("sudo-cutin-tag");
    text.append(this.tag, this.title);
    meta.append(this.spin, text);
    this.band.append(div("sudo-cutin-frame"), ...this.arts.values(), div("sudo-cutin-sheen"), meta);

    this.badge = div("sudo-cutin-badge");
    this.badgeTitle = div("sudo-cutin-title");
    this.badgeTag = div("sudo-cutin-tag");
    this.badge.append(this.badgeTag, this.badgeTitle);

    this.host.append(this.dim, this.band, this.badge);
    parent.appendChild(this.host);
  }

  /** Plays the announcement: the framed banner with the arena dim, or the still badge when `full` is false. */
  trigger(figureId: string, programLabel: string, teamHex: number, full: boolean): void {
    const look = this.looks.get(figureId);
    const now = performance.now();
    if (!look || now - this.lastAt < CUT_IN_MS * 0.6) return;
    this.lastAt = now;
    for (const [key, art] of this.arts) art.hidden = key !== figureId;
    const glyph = this.glyphs.get(figureId);
    if (glyph) this.spin.replaceChildren(glyph);
    this.spin.classList.toggle("still", look.glyph ? !look.glyph.spins : false);
    if (this.worn) this.host.classList.remove(this.worn);
    this.worn = look.style?.className ?? null;
    if (this.worn) this.host.classList.add(this.worn);
    this.tag.textContent = look.tag;
    this.badgeTag.textContent = `${look.tag.split("//")[0].trim()} //`;

    this.host.style.setProperty("--cutin-team", `#${teamHex.toString(16).padStart(6, "0")}`);
    if (look.accent) this.host.style.setProperty("--cutin-accent", look.accent);
    else this.host.style.removeProperty("--cutin-accent");
    const label = programLabel.trim().toUpperCase() || (look.fallbackTitle ?? "OVERRIDE");
    this.title.textContent = label;
    this.badgeTitle.textContent = label;

    for (const el of [this.band, this.dim, this.badge]) el.classList.remove("active");
    // Restarted on the next frame: forcing a layout here would stall the frame of the key press.
    requestAnimationFrame(() => {
      for (const el of full ? [this.band, this.dim] : [this.badge]) el.classList.add("active");
    });
  }

  dispose(): void {
    this.host.remove();
  }
}
