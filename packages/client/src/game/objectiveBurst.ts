import { Axes, Shape, type Particle } from "./vfxParticle.ts";

export type ObjectiveBody = "node" | "gate" | "core" | "wrecker" | "relay";
export type Emission = Partial<Particle> & Pick<Particle, "shape" | "x" | "y" | "size" | "color" | "life">;

export function objectiveBurst(kind: ObjectiveBody, x: number, y: number, color: number, radius: number, reduced: boolean, emit: (p: Emission) => void): void {
  const height = { node: 3.1, gate: 2.2, core: 3.8, wrecker: 1.7, relay: 1.5 }[kind];
  const spread = Math.max(1.55, radius);
  if (kind === "relay") {
    // Team-coloured capture ring and rising column with soft glow (no flat 2D starburst).
    emit({ shape: Shape.Ring, x, y, size: spread * 1.9, color, life: 0.62, extra: 0.5, alpha: reduced ? 0.55 : 0.9 });
    emit({ shape: Shape.Glow, axes: Axes.Billboard, x, h: height, y: y + spread * 0.65, size: spread * 1.15, color, life: 0.24, extra: 7, alpha: reduced ? 0.4 : 0.8 });
    emit({ shape: Shape.Column, axes: Axes.Billboard, x, y, h: 1.8, vh: reduced ? 0 : 1.4, size: spread * 0.55, tall: 2.2, color, life: 0.85, extra: 1, alpha: 0.85 });
    return;
  }
  emit({ shape: Shape.Pressure, x, y, size: spread * 1.75, color: 0xceab87, life: 0.65, alpha: reduced ? 0.22 : 0.40 });
  emit({ shape: Shape.Glow, axes: Axes.Billboard, x, h: height, y: y + spread * 0.65, size: spread * 1.38, color: kind === "wrecker" ? 0xffa812 : 0xffa454, life: 0.24, extra: 7, alpha: reduced ? 0.45 : 0.94 });
  for (let i = 0; i < (reduced ? 2 : 6); i++) {
    const a = i * 2.4;
    emit({shape: Shape.Glow, axes: Axes.Billboard, x: x + spread * Math.cos(a)*0.76, y: y + spread * Math.sin(a)*0.76,
      h: 0.26, vh: 0.28, size: 0.13 + (i%3)*0.06, grow: 0.4, color: 0xff922f, life: 1.65, delay: 0.10 + i*0.07});
  }
  for (let i = 0; i < (reduced ? 1 : 3); i++) {
    emit({
      shape: Shape.Smoke, axes: Axes.Billboard, x: x + (i - 1) * 0.5, h: height * 0.62, y: y + spread * 0.75,
      size: spread * 0.45, grow: 2.25, vh: 0.85, color: 0x797583, life: 1.65, delay: i * 0.085, alpha: 0.58
    });
  }
}
