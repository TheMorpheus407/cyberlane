import type { HoloShape } from "./holograms.ts";

export type ProgramBolt = Extract<HoloShape, { kind: "bolt" }>;
interface Tip { x: number; h: number; y: number }
interface Launch { x: number; y: number; tip: Tip | null; seen: number; travel: number }

// Apply the offset only on the outgoing part. A returning or piercing shot can cross
// the release position again and must stay on its authoritative path there.
export class ProgramLaunch {
  private readonly shots = new Map<number | object, Launch>();
  private frame = 0;

  begin(): void {
    for (const [key, entry] of this.shots) if (entry.seen < this.frame) this.shots.delete(key);
    this.frame++;
  }

  bolt(key: number | object, shape: ProgramBolt, release: () => Tip | null): ProgramBolt {
    let launch = this.shots.get(key);
    if (!launch) {
      launch = { x: shape.x, y: shape.y, tip: release(), travel: 0, seen: this.frame };
      this.shots.set(key, launch);
    }
    launch.seen = this.frame;
    const tip = launch.tip;
    if (!tip) return shape;
    launch.travel = Math.max(launch.travel, Math.hypot(shape.x - launch.x, shape.y - launch.y));
    const weight = Math.max(0, 1 - launch.travel / 2.4);
    return {
      ...shape, x: shape.x + (tip.x - launch.x) * weight, y: shape.y + (tip.y - launch.y) * weight,
      height: 0.52 + (tip.h - 0.52) * weight, travel: launch.travel
    };
  }
}
