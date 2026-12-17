import type { MapData } from "@cyberlane/protocol";
import { CSS_TEAM } from "../colors.ts";
import type { FogField } from "../fog.ts";
import type { Nav } from "../nav.ts";
import { drawObjectiveMark } from "./minimapObjectives.ts";
import type { MinimapModel } from "./minimapModel.ts";

export function canvasContext(canvas: HTMLCanvasElement): CanvasRenderingContext2D {
  // Fog pixels come from the CPU every update. Keep the small map and its input layers on the same raster backend.
  const ctx = canvas.getContext("2d", { willReadFrequently: true });
  if (!ctx) throw new Error("Minimap requires a canvas context");
  return ctx;
}

function canvasOf(width: number, height: number): HTMLCanvasElement {
  const canvas = document.createElement("canvas");
  canvas.width = width;
  canvas.height = height;
  return canvas;
}

const VOID = "#080f19";
const LINE = "#34465c";
const INK = "#dcefff";

export class MinimapCanvas {
  private readonly ctx: CanvasRenderingContext2D;
  private readonly base: HTMLCanvasElement;
  private readonly fog: CanvasRenderingContext2D;
  private readonly fogImage: ImageData;
  private readonly scale: number;

  constructor(canvas: HTMLCanvasElement, map: MapData, grid: Nav["grid"], field: FogField) {
    this.ctx = canvasContext(canvas);
    this.scale = canvas.width / map.width;
    this.base = canvasOf(canvas.width, canvas.height);
    const layer = canvasContext(this.base);
    const gridCanvas = canvasOf(grid.cols, grid.rows);
    const gridContext = canvasContext(gridCanvas);
    const img = gridContext.createImageData(grid.cols, grid.rows);
    for (let i = 0; i < grid.open.length; i++) {
      const open = grid.open[i] === 1;
      img.data[i * 4] = open ? 54 : 12;
      img.data[i * 4 + 1] = open ? 70 : 20;
      img.data[i * 4 + 2] = open ? 91 : 32;
      img.data[i * 4 + 3] = 255;
    }
    gridContext.putImageData(img, 0, 0);
    const s = this.scale;
    layer.drawImage(gridCanvas, 0, 0, canvas.width, canvas.height);
    layer.strokeStyle = "rgba(168,220,255,0.23)";
    layer.lineWidth = 1.1;
    for (const lane of map.lanes) {
      if (!lane.waypoints.length) continue;
      layer.beginPath();
      layer.moveTo(lane.waypoints[0].x * s, lane.waypoints[0].y * s);
      for (const point of lane.waypoints.slice(1)) layer.lineTo(point.x * s, point.y * s);
      layer.stroke();
    }
    layer.fillStyle = "rgba(40,110,100,0.5)";
    for (const cover of map.cover) {
      layer.fillRect((cover.x - cover.w / 2) * s, (cover.y - cover.h / 2) * s, cover.w * s, cover.h * s);
    }
    for (const base of map.bases) {
      layer.fillStyle = CSS_TEAM[base.team];
      layer.globalAlpha = 0.12;
      layer.beginPath();
      layer.arc(base.x * s, base.y * s, base.r * s, 0, Math.PI * 2);
      layer.fill();
    }
    layer.globalAlpha = 1;

    this.fog = canvasContext(canvasOf(field.cols, field.rows));
    this.fogImage = this.fog.createImageData(field.cols, field.rows);
    for (let i = 0; i < field.value.length; i++) {
      this.fogImage.data[i * 4] = 5;
      this.fogImage.data[i * 4 + 1] = 9;
      this.fogImage.data[i * 4 + 2] = 15;
    }
  }

  private lastFogVersion = -1;

  draw(model: MinimapModel, visibility: Float32Array, fogVersion?: number): void {
    const c = this.ctx;
    const s = this.scale;
    const { width, height } = c.canvas;
    c.drawImage(this.base, 0, 0);
    if (fogVersion === undefined || fogVersion !== this.lastFogVersion) {
      this.lastFogVersion = fogVersion ?? -1;
      for (let i = 0; i < visibility.length; i++) this.fogImage.data[i * 4 + 3] = Math.round((1 - visibility[i]) * 138);
      this.fog.putImageData(this.fogImage, 0, 0);
    }
    c.drawImage(this.fog.canvas, 0, 0, width, height);

    for (const st of model.structures) {
      const x = st.x * s;
      const y = st.y * s;
      const r = st.kind === "core" ? 5.5 : st.kind === "gate" ? 4 : 3;
      c.fillStyle = CSS_TEAM[st.team];
      c.strokeStyle = VOID;
      c.lineWidth = 1;
      c.globalAlpha = st.status === "up" ? 1 : .35;
      c.beginPath();
      if (st.kind === "gate") c.rect(x - r, y - r, 2 * r, 2 * r);
      else {
        c.moveTo(x, y - r);
        c.lineTo(x + r, y);
        c.lineTo(x, y + r);
        c.lineTo(x - r, y);
        c.closePath();
      }
      c.fill();
      c.stroke();
    }
    c.globalAlpha = 1;
    for (const mark of model.places) drawObjectiveMark(c, mark, s);
    for (const drone of model.drones) {
      c.fillStyle = CSS_TEAM[drone.team];
      c.fillRect(drone.x * s - 1, drone.y * s - 1, 2, 2);
    }
    for (const mark of model.things) drawObjectiveMark(c, mark, s);
    for (const unit of model.operatives) this.dot(unit.x * s, unit.y * s, 3.8, CSS_TEAM[unit.team], VOID, 1.2);
    if (model.footprint.length) {
      c.beginPath();
      for (const [i, point] of model.footprint.entries()) {
        if (i === 0) c.moveTo(point.x * s, point.y * s);
        else c.lineTo(point.x * s, point.y * s);
      }
      c.closePath();
      c.strokeStyle = "rgba(220,239,255,.72)";
      c.lineWidth = 1;
      c.stroke();
    }
    if (model.self) this.dot(model.self.x * s, model.self.y * s, 4.7, CSS_TEAM[model.self.team], INK, 1.7);
    for (const ring of model.rings) {
      c.globalAlpha = ring.alpha;
      c.strokeStyle = ring.team ? CSS_TEAM[ring.team] : INK;
      c.lineWidth = 1.5;
      c.beginPath();
      c.arc(ring.x * s, ring.y * s, ring.radius, 0, Math.PI * 2);
      c.stroke();
    }
    c.globalAlpha = 1;
    // Keeping the inner line in the bitmap avoids duplicated compositor edges on GPU captures.
    c.strokeStyle = LINE;
    c.lineWidth = 1;
    c.strokeRect(0.5, 0.5, width - 1, height - 1);
  }

  private dot(x: number, y: number, radius: number, color: string, edge: string, width: number): void {
    const c = this.ctx;
    c.beginPath();
    c.arc(x, y, radius, 0, Math.PI * 2);
    c.fillStyle = color;
    c.fill();
    c.strokeStyle = edge;
    c.lineWidth = width;
    c.stroke();
  }
}
