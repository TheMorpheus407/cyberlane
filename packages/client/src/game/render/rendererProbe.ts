// Asks the browser which renderer WebGL uses, and keeps what a match measured for the menu.
import type { FrameFigure } from "./rendererInfo.ts";

let asked: string | null = null;

/**
 * The renderer string, or "" without WebGL 2 (which the match needs). Asked once per page on a context of its own, which is given back at
 * once: a match needs the answer before it creates its context, because multisampling cannot be changed later.
 */
export function rendererName(): string {
  if (asked !== null) return asked;
  asked = "";
  try {
    const canvas = document.createElement("canvas");
    canvas.width = canvas.height = 1;
    const gl = canvas.getContext("webgl2", { powerPreference: "high-performance" });
    if (gl) {
      const ext = gl.getExtension("WEBGL_debug_renderer_info");
      asked = String((ext ? gl.getParameter(ext.UNMASKED_RENDERER_WEBGL) : null) || gl.getParameter(gl.RENDERER) || "");
      gl.getExtension("WEBGL_lose_context")?.loseContext();
    }
  } catch {
    asked = "";
  }
  return asked;
}

const FRAME_KEY = "cyberlane.frame.v1";
const NOTICE_KEY = "cyberlane.renderer-notice.v1";

function read(key: string): string | null {
  try {
    return localStorage.getItem(key);
  } catch {
    return null;
  }
}

function write(key: string, value: string): void {
  try {
    localStorage.setItem(key, value);
  } catch {
    // private mode: kept for this page only
  }
}

/** The frame time of the last match, for the menu. */
export function lastFrameFigure(): FrameFigure | null {
  try {
    const f = JSON.parse(read(FRAME_KEY) ?? "null") as Partial<FrameFigure> | null;
    return f && typeof f.average === "number" && typeof f.p95 === "number" ? { average: f.average, p95: f.p95 } : null;
  } catch {
    return null;
  }
}

export function rememberFrameFigure(f: FrameFigure | null): void {
  if (f) write(FRAME_KEY, JSON.stringify(f));
}

/** The renderer the software notice was last dismissed for. */
export function noticeSeen(): string | null {
  return read(NOTICE_KEY);
}

export function dismissNotice(key: string): void {
  write(NOTICE_KEY, key);
}
