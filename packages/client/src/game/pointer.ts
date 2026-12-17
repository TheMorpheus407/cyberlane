export interface Point { x: number; y: number }
export interface Bounds { width: number; height: number }

type LockPhase = "free" | "requested" | "locked" | "releasing";

export interface PointerState {
  position: Point;
  bounds: Bounds;
  phase: LockPhase;
  inside: boolean;
  available: boolean;
  enabled: boolean;
}

export type PointerEvent =
  | { type: "resize"; bounds: Bounds }
  | { type: "absolute" | "relative"; point: Point }
  | { type: "context"; enabled: boolean; available: boolean }
  | { type: "leave" | "request" | "release" | "error" }
  | { type: "lock"; locked: boolean };

const EDGE = 10;

export function clampAxis(value: number, max: number): number {
  return Math.max(0, Math.min(value, max));
}

function clampPoint(point: Point, bounds: Bounds): Point {
  return { x: clampAxis(point.x, bounds.width - 1), y: clampAxis(point.y, bounds.height - 1) };
}

export function initialPointer(bounds: Bounds): PointerState {
  return { position: { x: bounds.width / 2, y: bounds.height / 2 }, bounds, phase: "free", inside: false, available: false, enabled: false };
}

export function updatePointer(state: PointerState, event: PointerEvent): PointerState {
  switch (event.type) {
    case "resize":
      return { ...state, bounds: event.bounds, position: clampPoint(state.position, event.bounds) };
    case "absolute":
      if (state.phase === "locked" || !state.available) return state;
      return { ...state, position: event.point, inside: true };
    case "relative":
      if (state.phase !== "locked") return state;
      return { ...state, position: clampPoint({ x: state.position.x + event.point.x, y: state.position.y + event.point.y }, state.bounds) };
    case "context": {
      const phase = event.enabled && event.available || state.phase === "free" ? state.phase : "releasing";
      return { ...state, enabled: event.enabled, available: event.available, phase, inside: state.inside && event.available && phase !== "releasing" };
    }
    case "leave":
      return state.phase === "locked" ? state : { ...state, inside: false };
    case "request":
      if (!state.available || !state.enabled || state.phase !== "free") return state;
      return { ...state, phase: "requested" };
    case "release":
      return { ...state, phase: state.phase === "free" ? "free" : "releasing", inside: false };
    case "error":
      return { ...state, phase: "free" };
    case "lock":
      if (!event.locked) return { ...state, phase: "free", inside: false };
      if (state.phase !== "requested" || !state.available || !state.enabled) return { ...state, phase: "releasing", inside: false };
      return { ...state, phase: "locked", inside: true, position: clampPoint(state.position, state.bounds) };
  }
}

export function pointerPan(state: PointerState, enabled: boolean): Point {
  if (!enabled || !state.available || !state.inside) return { x: 0, y: 0 };
  const axis = (value: number, size: number): number => {
    const edge = Math.min(EDGE, size / 4);
    return value < edge ? -1 : value >= size - edge ? 1 : 0;
  };
  return { x: axis(state.position.x, state.bounds.width), y: axis(state.position.y, state.bounds.height) };
}
