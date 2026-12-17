import "../ui/graphics.css";
import type { QualityPreference, WorldQuality } from "../game/render/quality.ts";
import { graphicsStatus, softwareNotice } from "../game/render/rendererInfo.ts";
import type { FrameFigure } from "../game/render/rendererInfo.ts";
import { dismissNotice, lastFrameFigure, noticeSeen, rendererName } from "../game/render/rendererProbe.ts";
import { button, el } from "./dom.ts";

/** What a running match adds to the status: the tier it draws at and its frame time now. */
export interface LiveGraphics {
  tier: WorldQuality;
  frame(): FrameFigure | null;
}

/** The lines "drawn by, renderer, quality, frame time" of the settings. In a match the frame time is live. */
export function graphicsStatusPanel(preference: () => QualityPreference, live?: LiveGraphics): HTMLElement {
  const panel = el("dl", "gfx-status");
  panel.setAttribute("aria-label", "Graphics");
  const row = (title: string): HTMLElement => {
    el("dt", "gfx-name", panel, title);
    return el("dd", "gfx-value", panel);
  };
  const drawnBy = row("Drawn by");
  const renderer = row("Renderer");
  const quality = row("Quality in force");
  const frame = row(live ? "Frame time" : "Frame time, last match");
  const draw = (): void => {
    const s = graphicsStatus(rendererName(), preference(), live?.tier ?? null, live ? live.frame() : lastFrameFigure());
    drawnBy.textContent = s.drawnBy;
    drawnBy.classList.toggle("is-software", !s.hardware);
    renderer.textContent = s.renderer;
    quality.textContent = s.quality;
    frame.textContent = s.frame ?? "not measured yet";
  };
  draw();
  if (live) {
    const timer = window.setInterval(() => {
      if (!panel.isConnected) {
        window.clearInterval(timer);
        return;
      }
      if (!document.hidden) draw();
    }, 500);
  }
  panel.addEventListener("gfx-refresh", draw);
  return panel;
}

/** The notice for a picture drawn on the CPU, or null when there is nothing to say (again). */
export function softwareNoticePanel(): HTMLElement | null {
  const notice = softwareNotice(rendererName(), noticeSeen());
  if (!notice) return null;
  const box = el("section", "gfx-notice ui-panel");
  box.setAttribute("role", "status");
  el("strong", "gfx-notice-title", box, notice.title);
  const list = el("ol", "gfx-notice-steps", box);
  for (const step of notice.steps) el("li", "", list, step);
  button(box, "Understood", () => {
    dismissNotice(notice.key);
    box.remove();
  }, "gfx-notice-close");
  return box;
}
