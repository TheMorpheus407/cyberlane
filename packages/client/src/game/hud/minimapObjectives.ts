import { CSS_TEAM } from "../colors.ts";
import type { MinimapModel } from "./minimapModel.ts";

const INK = "#dcefff";
const BACK = "rgba(5, 7, 11, 0.88)";
type Mark = MinimapModel["places"][number] | MinimapModel["things"][number];

export function drawObjectiveMark(c: CanvasRenderingContext2D, mark: Mark, scale: number): void {
  c.save();
  c.translate(mark.x * scale, mark.y * scale);
  c.lineWidth = 1.25;
  switch (mark.kind) {
    case "relay": {
      c.fillStyle = BACK;
      c.strokeStyle = mark.owner ? CSS_TEAM[mark.owner] : INK;
      c.setLineDash(mark.locked ? [2, 2] : []);
      c.beginPath();
      c.arc(0, 0, 6.5, 0, Math.PI * 2);
      c.fill();
      c.stroke();
      c.setLineDash([]);
      c.fillStyle = c.strokeStyle;
      c.beginPath();
      c.moveTo(0, -4.3);
      c.lineTo(3.1, 3.5);
      c.lineTo(-3.1, 3.5);
      c.closePath();
      c.fill();
      if (mark.capturing && mark.progress !== null) {
        c.strokeStyle = CSS_TEAM[mark.capturing];
        c.lineWidth = 2;
        c.beginPath();
        c.arc(0, 0, 8.6, -Math.PI / 2, -Math.PI / 2 + Math.PI * 2 * Math.max(0.02, mark.progress));
        c.stroke();
      }
      break;
    }
    case "wrecker": {
      c.save();
      c.rotate(Math.PI / 4);
      c.fillStyle = BACK;
      c.strokeStyle = mark.fighting ? "#ff6b6b" : mark.up ? INK : "rgba(220,239,255,0.55)";
      c.fillRect(-5, -5, 10, 10);
      c.strokeRect(-5, -5, 10, 10);
      if (mark.up) {
        c.fillStyle = c.strokeStyle;
        c.fillRect(-2.4, -2.4, 4.8, 4.8);
      }
      c.restore();
      break;
    }
    case "pickup": {
      c.rotate(Math.PI / 4);
      c.fillStyle = BACK;
      c.fillRect(-3.6, -3.6, 7.2, 7.2);
      c.strokeStyle = INK;
      c.fillStyle = INK;
      if (mark.dropped) c.strokeRect(-2.3, -2.3, 4.6, 4.6);
      else c.fillRect(-2.4, -2.4, 4.8, 4.8);
      break;
    }
    case "mech": {
      c.fillStyle = CSS_TEAM[mark.team];
      c.fillRect(-3.5, -3.5, 7, 7);
      c.strokeStyle = INK;
      c.strokeRect(-5.5, -5.5, 11, 11);
      break;
    }
  }
  if ("timer" in mark && mark.timer !== null) {
    c.font = "700 10px system-ui, sans-serif";
    c.textAlign = "center";
    c.textBaseline = "top";
    const w = c.measureText(mark.timer).width + 4;
    c.fillStyle = BACK;
    c.fillRect(-w / 2, 8, w, 12);
    c.fillStyle = INK;
    c.fillText(mark.timer, 0, 9);
  }
  c.restore();
}
