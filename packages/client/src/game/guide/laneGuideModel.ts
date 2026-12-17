import type { MapData, Point, TeamName } from "@cyberlane/sim";
import type { Nav } from "../nav.ts";
import { shapeDistance } from "../world/fields.ts";

export interface LaneMark extends Point {
  direction: Point;
}

type Walker = Point & { alive: boolean; inBase: boolean };

const SPACING = 7;

function sampleRoute(start: Point, path: readonly number[]): LaneMark[] {
  const marks: LaneMark[] = [];
  let previous = start;
  let remaining = SPACING;
  for (let i = 0; i < path.length; i += 2) {
    const end = { x: path[i], y: path[i + 1] };
    const dx = end.x - previous.x;
    const dy = end.y - previous.y;
    const length = Math.hypot(dx, dy);
    if (!length) continue;
    const direction = { x: dx / length, y: dy / length };
    while (remaining < length) {
      marks.push({ x: previous.x + direction.x * remaining, y: previous.y + direction.y * remaining, direction });
      remaining += SPACING;
    }
    remaining -= length;
    if (i + 2 === path.length) marks.push({ ...end, direction });
    previous = end;
  }
  return marks;
}

export class LaneGuideModel {
  private readonly laneFloors: MapData["walkable"];
  private readonly exit: Point;
  private readonly nav: Nav;
  private origin: Point | null = null;
  finished = false;
  marks: LaneMark[] = [];

  constructor(map: MapData, team: TeamName, nav: Nav) {
    this.nav = nav;
    this.laneFloors = map.walkable.filter(s => s.tag === "lane");
    const base = map.bases.find(b => b.team === team)!;
    const points = map.lanes[0].waypoints;
    const entrance = team === "A" ? points[0] : points[points.length - 1];
    const dx = entrance.x - base.x;
    const dy = entrance.y - base.y;
    // The lane and plaza overlap. Aim far enough past their seam to finish the walk.
    const scale = (base.r + 3) / Math.hypot(dx, dy);
    this.exit = { x: base.x + dx * scale, y: base.y + dy * scale };
  }

  ordered(self: Walker): void {
    if (this.finished || this.origin || !self.inBase) return;
    this.origin = { x: self.x, y: self.y };
    // Backstreet's centreline runs through the Core and Gate. Use the near shoulder of the lane.
    this.exit.y += self.y <= this.exit.y ? -6 : 6;
  }

  observe(self: Walker): void {
    if (this.finished || !self.alive) return;
    if (!self.inBase && this.laneFloors.some(s => shapeDistance(s, self.x, self.y) <= 0)) {
      this.finished = true;
      this.marks = [];
      return;
    }
    if (!this.origin) return;
    const next = this.marks[0];
    if (next) {
      const distance = Math.hypot(self.x - next.x, self.y - next.y);
      // Keep the target steady while the player aims. Rejoin the route after a detour.
      const ahead = (next.x - self.x) * next.direction.x + (next.y - self.y) * next.direction.y;
      if (ahead > 0 && distance > 2.3 && distance < SPACING + 3) return;
    } else if (Math.hypot(self.x - this.origin.x, self.y - this.origin.y) < 0.02) return;
    const path = this.nav.path(self.x, self.y, this.exit.x, this.exit.y);
    this.marks = path ? sampleRoute(self, path) : [];
  }
}
