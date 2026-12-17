import type { MapData, PlayerView, TeamName } from "@cyberlane/protocol";
import type { FogField } from "./fog.ts";
import type { Nav } from "./nav.ts";
import type { MinimapMark } from "./objectives.ts";
import { el } from "./hud/dom.ts";
import { icon } from "./hud/icons.ts";
import { MinimapCanvas } from "./hud/minimapCanvas.ts";
import { minimapModel, type MapPing, type MapPoint } from "./hud/minimapModel.ts";
import { eventPoint } from "./virtualPointer.ts";

export interface MinimapActions {
  look(x: number, y: number): void;
  move(x: number, y: number): void;
}

export class Minimap {
  private readonly canvas: HTMLCanvasElement;
  private readonly frame: HTMLElement;
  private readonly renderer: MinimapCanvas;
  private readonly fog: FogField;
  private dragging = false;
  private pings: MapPing[] = [];
  private marks: readonly MinimapMark[] = [];

  constructor(parent: HTMLElement, map: MapData, nav: Nav, fog: FogField, actions: MinimapActions) {
    this.fog = fog;
    this.frame = el("section", "hud-map hud-frame", parent);
    const header = el("div", "hud-map-head", this.frame);
    el("span", "hud-label", header, map.name);
    header.appendChild(icon("map"));
    this.canvas = el("canvas", "minimap", this.frame);
    this.canvas.setAttribute("aria-label", "Minimap");
    this.canvas.width = 280;
    this.canvas.height = Math.round(this.canvas.width * map.height / map.width);
    this.renderer = new MinimapCanvas(this.canvas, map, nav.grid, fog);

    const toMap = (event: PointerEvent): MapPoint => {
      const r = this.canvas.getBoundingClientRect();
      const p = eventPoint(event);
      return { x: (p.x - r.left) * map.width / r.width, y: (p.y - r.top) * map.height / r.height };
    };
    this.canvas.addEventListener("pointerdown", (event) => {
      event.stopPropagation();
      event.preventDefault();
      const point = toMap(event);
      if (event.button === 2) actions.move(point.x, point.y);
      else if (event.button === 0) {
        this.dragging = true;
        if (event.isTrusted) this.canvas.setPointerCapture(event.pointerId);
        actions.look(point.x, point.y);
      }
    });
    this.canvas.addEventListener("pointermove", (event) => {
      if (!this.dragging) return;
      const point = toMap(event);
      actions.look(point.x, point.y);
    });
    const endDrag = (): void => { this.dragging = false; };
    this.canvas.addEventListener("pointerup", endDrag);
    this.canvas.addEventListener("pointercancel", endDrag);
    this.canvas.addEventListener("lostpointercapture", endDrag);
    this.canvas.addEventListener("contextmenu", (event) => event.preventDefault());
  }

  ping(x: number, y: number, team: TeamName | null): void {
    this.pings.push({ x, y, team, at: performance.now() });
    if (this.pings.length > 6) this.pings.shift();
  }

  get lastMarks(): readonly MinimapMark[] {
    return this.marks;
  }

  draw(view: PlayerView, self: MapPoint | null, footprint: MapPoint[], marks: MinimapMark[] = [], now = performance.now()): void {
    const model = minimapModel(view, self, footprint, marks, this.pings, now);
    this.pings = model.activePings;
    this.marks = marks;
    this.renderer.draw(model, this.fog.value, this.fog.version);
  }

  dispose(): void {
    this.frame.remove();
  }
}
