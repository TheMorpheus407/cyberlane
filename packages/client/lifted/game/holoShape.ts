// HoloShape, HoloStyle (with HoloLook) of packages/client/src/game/holograms.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.

export type HoloLook = "kinetic" | "tech" | "override" | "none";

export type HoloShape =
  /** A skillshot path from (x, y) along the unit direction (dx, dy): rectangle of `width` with an arrow head at the end. */
  | { kind: "line"; x: number; y: number; dx: number; dy: number; length: number; width: number }
  /** A sector with its apex at (x, y), opening `angle` degrees around (dx, dy), radius `range`. */
  | { kind: "cone"; x: number; y: number; dx: number; dy: number; range: number; angle: number }
  | { kind: "circle"; x: number; y: number; radius: number }
  /** Area around the caster: a ring band from inner to outer. */
  | { kind: "ring"; x: number; y: number; inner: number; outer: number }
  /** Target marker on a unit: corner brackets / reticle around a unit of `radius`. */
  | { kind: "target"; x: number; y: number; radius: number }
  /** Thin outline of a maximum cast range around the caster (no fill). */
  | { kind: "range"; x: number; y: number; radius: number }
  /** A travelling Program shot: a short bright bolt of `width` pointing along (dx, dy). */
  | { kind: "bolt"; x: number; y: number; dx: number; dy: number; width: number; height?: number; travel?: number }
  /** A shield around a unit: hexagonal bubble outline of `radius`. */
  | { kind: "shield"; x: number; y: number; radius: number };

export interface HoloStyle {
  /** Team colour. */
  color: number;
  /** Pattern: the damage type, or "none" for shields, heals, buffs and movement. */
  look: HoloLook;
  /** 0..1 overall strength; preview while aiming ~0.55, live zones ~0.7, flash on commit 1. */
  opacity?: number;
  /** Enemy announcement aimed at you: dark halo, thicker pulsing outline, edges marching inwards, drawn above the rest. */
  warn?: boolean;
  /** Fill progress 0..1 for telegraphs: an inner shape grows to the outline; target brackets close in. */
  progress?: number;
  /** Aim preview that is out of range or blocked: grey, dashed outline. */
  invalid?: boolean;
}
