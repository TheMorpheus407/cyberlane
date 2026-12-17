import * as THREE from "three";
import { bayPoint, type StreetVolume } from "./shopPlan.ts";
import { canvasBrush } from "./paint.ts";
import type { KitDims, Placement } from "./placements.ts";
import { footprint } from "./placements.ts";
import { toonLight } from "../toon.ts";

export function lightBake(width: number, height: number, placements: Placement[],
  kit: Record<string, KitDims>, props: StreetVolume[]): THREE.CanvasTexture {
  const ppm = 8;
  const g = canvasBrush(width * ppm, height * ppm);
  g.scale(ppm, ppm);
  const dusk = g.createLinearGradient(0, height, width * 0.8, 0);
  dusk.addColorStop(0, "#ffefe3");
  dusk.addColorStop(0.54, "#ebeaf0");
  dusk.addColorStop(1, "#c7d8eb");
  g.fillStyle = dusk;
  g.fillRect(0, 0, width, height);
  const sun = toonLight.dir.value;
  // Only permanent architecture casts into this bake. Movable and destructible models own their contact shadows.
  function cast(points: number[][], elevation: number): void {
    const dx = -sun.x / sun.y * elevation, dy = -sun.z / sun.y * elevation;
    g.beginPath();
    for (let i = 0; i < points.length; i++) {
      const [x, y] = points[i], [u, v] = points[(i + 1) % points.length];
      if ((u - x) * dy - (v - y) * dx >= 0) continue;
      g.moveTo(x, y); g.lineTo(x + dx, y + dy);
      g.lineTo(u + dx, v + dy); g.lineTo(u, v); g.closePath();
    }
    g.fillStyle = "#9aaac0";
    g.fill();
  }
  for (const p of placements) {
    const dims = kit[p.part];
    if (!p.solid || !dims) continue;
    cast(footprint(p, dims), dims.bbox_max[1] * p.sy);
  }
  for (const b of props) {
    const corners = [[-1,-1],[1,-1],[1,1],[-1,1]].map(([u,v]) => bayPoint(b, u*b.width/2,v*b.depth/2));
    cast(corners,b.height);
  }
  // Corner posts and returns also meet the pavement. Successive inset rectangles preserve that outline.
  for (const b of props) {
    g.save();
    g.translate(b.x,b.y); g.rotate(-b.yaw);
    const penumbra = Math.min(.75,b.height*.15);
    g.fillStyle = "rgba(19,29,47,0.17)";
    for (let layer=5;layer>=1;layer--) {
      const margin = penumbra*layer/5;
      g.beginPath();
      g.roundRect(-b.width/2-margin,-b.depth/2-margin,b.width+2*margin,b.depth+2*margin,margin);
      g.fill();
    }
    g.restore();
  }
  const texture = new THREE.CanvasTexture(g.canvas);
  texture.flipY = false;
  return texture;
}
