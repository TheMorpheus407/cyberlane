import type { Point } from "@cyberlane/sim";
import type { LaneMark } from "./laneGuideModel.ts";

type Project = (x: number, height: number, y: number) => Point & { visible: boolean };
type Placement = { kind: "ground"; x: number; y: number; angle: number } | { kind: "follow" };

export function laneGuidePlacement(marks: readonly LaneMark[], self: Point, w: number, h: number, project: Project): Placement {
  const feet = project(self.x, 0, self.y);
  const bar = project(self.x, 2.6, self.y);
  const clearOfFigure = (x: number, y: number) =>
    Math.abs(x - feet.x) > h * 0.13 || y < bar.y - h * 0.09 || y > feet.y + h * 0.09;

  // A player who pans ahead can click the next piece of the route already on screen.
  for (const mark of marks) {
    const p = project(mark.x, 0, mark.y);
    if (!p.visible || p.x < w * 0.05 || p.x > w * 0.95 || p.y < h * 0.18 || p.y > h * 0.73) continue;
    if (!clearOfFigure(p.x, p.y)) continue;
    const ahead = project(mark.x + mark.direction.x, 0, mark.y + mark.direction.y);
    return { kind: "ground", x: p.x, y: p.y, angle: Math.atan2(ahead.y - p.y, ahead.x - p.x) };
  }
  return { kind: "follow" };
}
