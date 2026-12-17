import type { Action, KeyMap } from "../keybindings.ts";
import { MatchFullscreen } from "./fullscreen.ts";
import { clampAxis, initialPointer, pointerPan, updatePointer } from "./pointer.ts";
import type { Point, PointerEvent as PointerChange } from "./pointer.ts";
import { VirtualPointer } from "./virtualPointer.ts";
import type { CursorMode } from "./virtualPointer.ts";

export interface InputHandlers {
  pointerDown(button: number, time: number): void;
  pointerUp(button: number): void;
  action(action: Action, down: boolean, time: number): void;
  /** A key went down: the action of the match's script it stands for, after handing the script the press; else null. */
  scriptKeyDown(code: string, shift: boolean): string | null;
  scriptKeyUp(action: string): void;
  wheel(deltaY: number): void;
  cancel(): void;
  capture(): boolean;
  suspended(): boolean;
  shopOpen(): boolean;
}

export class Input {
  readonly buttons = new Set<number>();
  readonly presses: number[] = [0, 0, 0, 0, 0];
  readonly held = new Set<Action>();
  /** Keys held down for the script: code to its action, so that the release reaches the same action after Shift changed. */
  private readonly scriptHeld = new Map<string, string>();
  private readonly events = new AbortController();
  private readonly virtual: VirtualPointer;
  private readonly root: HTMLElement;
  private readonly captureHint: HTMLSpanElement;
  private readonly matchFullscreen: MatchFullscreen;
  private state = initialPointer({ width: window.innerWidth, height: window.innerHeight });

  private readonly target: HTMLElement;
  private readonly handlers: InputHandlers;

  constructor(target: HTMLElement, keys: KeyMap, handlers: InputHandlers) {
    this.target = target;
    this.handlers = handlers;
    this.root = target.parentElement ?? target;
    this.virtual = new VirtualPointer(this.root, target);
    this.captureHint = document.createElement("span");
    this.captureHint.className = "match-capture-hint";
    this.captureHint.textContent = "Click the field to capture the mouse";
    this.captureHint.hidden = true;
    this.root.append(this.captureHint);
    const { signal } = this.events;
    const capture = { capture: true, signal };
    this.matchFullscreen = new MatchFullscreen(this.root, () => this.request(), signal);

    window.addEventListener("pointermove", this.move, capture);
    window.addEventListener("pointerdown", this.virtualDown, capture);
    window.addEventListener("pointerup", this.endPress, capture);
    window.addEventListener("pointercancel", this.endPress, capture);
    window.addEventListener("click", (event) => {
      if (event.isTrusted && this.locked && event.detail > 0) event.stopImmediatePropagation();
    }, capture);
    window.addEventListener("wheel", (event) => {
      if (!event.isTrusted || !this.locked) return;
      event.preventDefault();
      event.stopImmediatePropagation();
      this.virtual.wheel(event);
    }, { ...capture, passive: false });

    target.addEventListener("pointerdown", (event) => {
      this.absolute(event);
      if (!this.state.available) return;
      this.buttons.add(event.button);
      if (event.button >= 0 && event.button < this.presses.length) this.presses[event.button]++;
      this.handlers.pointerDown(event.button, event.timeStamp);
      if (event.isTrusted && event.pointerType === "mouse") this.request();
      event.preventDefault();
    }, { signal });
    target.addEventListener("click", (event) => {
      if (event.isTrusted) this.request();
    }, { signal });
    target.addEventListener("contextmenu", (event) => event.preventDefault(), { signal });
    target.addEventListener("wheel", (event) => {
      if (!this.state.available) return;
      event.preventDefault();
      this.handlers.wheel(event.deltaY);
    }, { signal, passive: false });

    document.documentElement.addEventListener("pointerleave", () => this.update({ type: "leave" }), { signal });
    window.addEventListener("blur", () => this.sync(false), { signal });
    window.addEventListener("focus", () => this.sync(), { signal });
    document.addEventListener("visibilitychange", () => this.sync(), { signal });
    document.addEventListener("pointerlockchange", this.lockChange, { signal });
    document.addEventListener("pointerlockerror", () => this.update({ type: "error" }), { signal });
    window.addEventListener("keydown", (event) => {
      if (!this.handlers.shopOpen()) return;
      const action = event.code === "Escape" ? "menu" : keys.actionOf(event);
      if (action !== "menu" && action !== "shop") return;
      if (action === "shop" && event.target instanceof HTMLElement && event.target.classList.contains("shop-search")) return;
      // Modal shortcuts must reach the shop even when a nested editor or field owns focus.
      event.preventDefault();
      event.stopPropagation();
      if (!event.repeat) this.handlers.action(action, true, event.timeStamp);
    }, capture);

    window.addEventListener("keydown", (event) => {
      if (event.code === "F11" && !event.repeat && typeof this.root.requestFullscreen === "function") {
        event.preventDefault();
        void this.fullscreen();
        return;
      }
      if (isTyping(event)) return;
      // A key of the script comes before the game's own binding of the same key.
      if (this.scriptHeld.has(event.code)) {
        event.preventDefault();
        return;
      }
      const scriptAction = event.ctrlKey || event.altKey || event.metaKey || this.handlers.suspended() ? null : this.handlers.scriptKeyDown(event.code, event.shiftKey);
      if (scriptAction !== null) {
        event.preventDefault();
        this.scriptHeld.set(event.code, scriptAction);
        return;
      }
      const action = keys.actionOf(event);
      if (!action) return;
      event.preventDefault();
      if (event.repeat || this.held.has(action)) return;
      if (this.handlers.suspended() && action !== "menu" && action !== "shop") return;
      this.held.add(action);
      this.handlers.action(action, true, event.timeStamp);
      if (action === "menu") this.release();
    }, { signal });
    window.addEventListener("keyup", (event) => {
      const scriptAction = this.scriptHeld.get(event.code);
      if (scriptAction !== undefined) {
        this.scriptHeld.delete(event.code);
        this.handlers.scriptKeyUp(scriptAction);
        event.preventDefault();
      }
      // The physical key can be released after Shift changes.
      for (const action of this.held) {
        if (keys.bindings[action].code === event.code) {
          this.held.delete(action);
          this.handlers.action(action, false, event.timeStamp);
          event.preventDefault();
        }
      }
    }, { signal });
    this.sync();
  }

  get inside(): boolean { return this.state.inside && (!this.locked || this.virtual.onField); }
  private get locked(): boolean { return this.state.phase === "locked"; }

  private update(event: PointerChange): void {
    this.state = updatePointer(this.state, event);
  }

  drawCaptureHint(aimingProgram: boolean): void {
    const { available, enabled, phase } = this.state;
    this.captureHint.toggleAttribute("hidden",
      aimingProgram || !available || !enabled || phase !== "free" || typeof this.target.requestPointerLock !== "function");
  }

  resize(): void {
    const rect = this.target.getBoundingClientRect();
    this.update({ type: "resize", bounds: { width: rect.width, height: rect.height } });
    if (this.locked) this.paint();
  }

  private paint(buttons?: number): void {
    const rect = this.target.getBoundingClientRect();
    this.virtual.update({ x: rect.left + this.state.position.x, y: rect.top + this.state.position.y }, buttons);
  }

  private absolute(event: MouseEvent): void {
    const rect = this.target.getBoundingClientRect();
    this.update({ type: "absolute", point: { x: event.clientX - rect.left, y: event.clientY - rect.top } });
  }

  private readonly move = (event: PointerEvent): void => {
    if (!event.isTrusted) return;
    if (!this.locked) {
      this.absolute(event);
      return;
    }
    event.stopImmediatePropagation();
    this.update({ type: "relative", point: { x: event.movementX, y: event.movementY } });
    this.paint(event.buttons);
  };

  private readonly virtualDown = (event: PointerEvent): void => {
    if (!event.isTrusted || !this.locked) return;
    event.preventDefault();
    event.stopImmediatePropagation();
    this.paint();
    this.virtual.down(event);
  };

  private readonly endPress = (event: PointerEvent): void => {
    if (this.buttons.delete(event.button)) this.handlers.pointerUp(event.button);
    if (!event.isTrusted || !this.locked) return;
    event.preventDefault();
    event.stopImmediatePropagation();
    if (event.type === "pointercancel") this.release();
    else this.virtual.up(event);
  };

  private clear(): void {
    this.virtual.clear();
    this.handlers.cancel();
    for (const action of this.held) this.handlers.action(action, false, performance.now());
    this.held.clear();
    for (const action of this.scriptHeld.values()) this.handlers.scriptKeyUp(action);
    this.scriptHeld.clear();
    for (const button of this.buttons) this.handlers.pointerUp(button);
    this.buttons.clear();
  }

  sync(focused = document.hasFocus()): void {
    const available = focused && !document.hidden && !this.handlers.suspended();
    const enabled = this.handlers.capture();
    if (available === this.state.available && enabled === this.state.enabled) return;
    this.update({ type: "context", available, enabled });
    if (!available || this.state.phase === "releasing") this.release();
  }

  request(): void {
    this.sync();
    if (typeof this.target.requestPointerLock !== "function") return;
    this.resize();
    const previous = this.state;
    this.update({ type: "request" });
    if (this.state === previous) return;
    const failed = (): void => {
      if (this.state.phase !== "locked") this.update({ type: "error" });
    };
    try {
      const request = this.target.requestPointerLock() as Promise<void> | undefined;
      void request?.catch(failed);
    } catch {
      failed();
    }
  }

  release(): void {
    this.update({ type: "release" });
    this.clear();
    if (document.pointerLockElement === this.target) document.exitPointerLock();
  }

  private readonly lockChange = (): void => {
    const ownLock = document.pointerLockElement === this.target;
    const wasLocked = this.locked;
    this.update({ type: "lock", locked: ownLock });
    if (this.locked) this.paint();
    else if (ownLock) document.exitPointerLock();
    else if (wasLocked) this.clear();
  };

  fullscreen(): Promise<void> {
    return this.matchFullscreen.toggle();
  }

  ndc(width: number, height: number): Point {
    return { x: this.state.position.x * 2 / width - 1, y: 1 - this.state.position.y * 2 / height };
  }

  pan(edge: boolean): Point {
    const { x, y } = pointerPan(this.state, edge);
    const axis = (value: number, plus: Action, minus: Action): number =>
      clampAxis(value + Number(this.held.has(plus)) - Number(this.held.has(minus)) + 1, 2) - 1;
    return { x: axis(x, "panRight", "panLeft"), y: axis(y, "panDown", "panUp") };
  }

  cursor(mode: CursorMode): void {
    if (this.locked) {
      this.paint();
      this.virtual.mode(mode);
    }
  }

  dispose(): void {
    this.release();
    this.events.abort();
    this.virtual.dispose();
    this.captureHint.remove();
  }
}

function isTyping(event: KeyboardEvent): boolean {
  const target = event.target;
  return target instanceof HTMLElement && (target.matches("input, textarea, select") || target.isContentEditable);
}
