// Accessibility visual equivalents for sound: 2-line <=40-char subtitles, persistent threat badges, fog-safe edge cues (pure).
import type { TransientItem } from "../game/hud/transientLayoutModel.ts";
import type { AudioSettings } from "./settingsModel.ts";

export type ThreatBadgeId = "structure_lock" | "core_under_fire" | "core_exposed" | "hard_control";

export interface ThreatBadge {
  id: ThreatBadgeId;
  label: string;
  severity: "danger" | "warn";
}

export type EdgeDirection = "left" | "right" | "top" | "bottom" | "center";

export interface EdgeCue {
  id: number;
  direction: EdgeDirection;
  label: string;
  severity: "danger" | "warn" | "objective";
  expiresAt: number;
}

export interface SubtitleEntry {
  id: number;
  speaker: string;
  lines: string[];
  kind: "announcer" | "voice";
  expiresAt: number;
}

const edgeSlots = {
  center: "upperCues",
  top: "upperCues",
  bottom: "lowerCues",
  left: "leftCues",
  right: "rightCues",
} as const satisfies Record<EdgeDirection, TransientItem>;

export type EdgeSlot = (typeof edgeSlots)[EdgeDirection];
export const edgeCueSlots = [...new Set(Object.values(edgeSlots))];

export interface AudioCuePresentation {
  subtitles: readonly SubtitleEntry[];
  badges: readonly ThreatBadge[];
  edges: ReadonlyMap<EdgeSlot, readonly EdgeCue[]>;
  scale: AudioSettings["subtitleScale"];
}

export const SUBTITLE_MAX_CHARS = 40;
export const SUBTITLE_MAX_LINES = 2;

/**
 * Word-wraps subtitle text into at most 2 lines of at most 40 characters each.
 * Truncates cleanly with an ellipsis only if a very long voice line exceeds 2x40 characters.
 */
export function wrapSubtitle(text: string, maxChars = SUBTITLE_MAX_CHARS, maxLines = SUBTITLE_MAX_LINES): string[] {
  const clean = text.trim().replace(/\s+/g, " ");
  if (!clean) return [];
  const words = clean.split(" ");
  const lines: string[] = [];
  let cur = "";
  for (let i = 0; i < words.length; i++) {
    const w = words[i];
    const next = cur ? `${cur} ${w}` : w;
    if (next.length <= maxChars) {
      cur = next;
    } else if (lines.length + 1 < maxLines) {
      if (cur) lines.push(cur);
      cur = w.slice(0, maxChars);
    } else {
      // Final line: append ellipsis if truncated
      const trimmed = cur.length >= maxChars ? cur.slice(0, maxChars - 1) : cur;
      cur = `${trimmed.replace(/[.,;:\s]+$/, "")}…`;
      break;
    }
  }
  if (cur) lines.push(cur);
  return lines.slice(0, maxLines);
}

/**
 * Computes screen-edge direction for a visible/public threat relative to the camera focus.
 * Strictly returns `"center"` when `source` is null (hidden in fog) so unseen attackers are NEVER leaked.
 */
export function cueDirection(
  source: { x: number; y: number } | null,
  listenX: number,
  listenY: number,
): EdgeDirection {
  if (!source) return "center";
  const dx = source.x - listenX;
  const dy = source.y - listenY;
  if (Math.hypot(dx, dy) < 2.5) return "center";
  if (Math.abs(dx) >= Math.abs(dy)) return dx < 0 ? "left" : "right";
  return dy < 0 ? "top" : "bottom";
}

export class AudioCuesModel {
  private nextId = 1;
  private readonly subs: SubtitleEntry[] = [];
  private readonly edges: EdgeCue[] = [];
  private badges: ThreatBadge[] = [];

  /** Adds a subtitle entry (works completely independently of master/speech volume or mute). */
  pushSubtitle(now: number, speaker: string, text: string, kind: "announcer" | "voice", durationSec: number): void {
    const lines = wrapSubtitle(text);
    if (lines.length === 0) return;
    const dur = Math.max(1.8, Math.min(6.0, durationSec + 0.65));
    // Keep subtitle stack clean: only one active entry per kind so announcer calls never stack awkwardly.
    for (let i = this.subs.length - 1; i >= 0; i--) {
      if (this.subs[i].kind === kind || kind === "announcer") this.subs.splice(i, 1);
    }
    this.subs.push({ id: this.nextId++, speaker, lines, kind, expiresAt: now + dur });
    while (this.subs.length > 2) this.subs.shift();
  }

  /** Adds a brief directional edge cue; pass `source: null` whenever the threat came from fog/unseen. */
  pushEdgeCue(
    now: number,
    source: { x: number; y: number } | null,
    listenX: number,
    listenY: number,
    label: string,
    severity: EdgeCue["severity"],
    durationSec = 1.6,
  ): void {
    const direction = cueDirection(source, listenX, listenY);
    // Replace existing cue in the same direction+label to avoid stacking duplicates.
    const existing = this.edges.find((e) => e.direction === direction && e.label === label);
    if (existing) {
      existing.expiresAt = Math.max(existing.expiresAt, now + durationSec);
      return;
    }
    this.edges.push({ id: this.nextId++, direction, label, severity, expiresAt: now + durationSec });
    if (this.edges.length > 6) this.edges.shift();
  }

  /** Updates persistent HUD threat indicators from current match state. */
  setThreats(state: {
    structureLock: boolean;
    coreUnderFire: boolean;
    coreExposed: boolean;
    hardControl: "stunned" | "rooted" | null;
  }): void {
    const out: ThreatBadge[] = [];
    if (state.structureLock) out.push({ id: "structure_lock", label: "STRUCTURE LOCK", severity: "danger" });
    if (state.hardControl) out.push({ id: "hard_control", label: state.hardControl === "stunned" ? "STUNNED" : "ROOTED", severity: "danger" });
    if (state.coreUnderFire) out.push({ id: "core_under_fire", label: "CORE UNDER FIRE", severity: "danger" });
    else if (state.coreExposed) out.push({ id: "core_exposed", label: "CORE EXPOSED", severity: "warn" });
    this.badges = out;
  }

  snapshot(now: number): { subtitles: SubtitleEntry[]; badges: ThreatBadge[]; edges: EdgeCue[] } {
    for (let i = this.subs.length - 1; i >= 0; i--) if (this.subs[i].expiresAt <= now) this.subs.splice(i, 1);
    for (let i = this.edges.length - 1; i >= 0; i--) if (this.edges[i].expiresAt <= now) this.edges.splice(i, 1);
    return { subtitles: this.subs.slice(), badges: this.badges.slice(), edges: this.edges.slice() };
  }

  presentation(now: number, settings: Pick<AudioSettings, "subtitles" | "visualCues" | "subtitleScale">): AudioCuePresentation {
    const snap = this.snapshot(now);
    const edges = new Map<EdgeSlot, EdgeCue[]>();
    if (settings.visualCues) {
      for (const edge of snap.edges) {
        const slot = edgeSlots[edge.direction];
        const group = edges.get(slot);
        if (group) group.push(edge);
        else edges.set(slot, [edge]);
      }
    }
    return {
      subtitles: settings.subtitles ? snap.subtitles : [],
      badges: settings.visualCues ? snap.badges : [],
      edges,
      scale: settings.subtitleScale,
    };
  }

  clear(): void {
    this.subs.length = 0;
    this.edges.length = 0;
    this.badges = [];
  }

  /** Clears combat threat badges & edge cues (e.g. when match ends) while keeping end-screen subtitles. */
  clearCombatCues(): void {
    this.edges.length = 0;
    this.badges = [];
  }
}
