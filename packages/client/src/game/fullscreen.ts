interface KeyboardLock {
  lock(codes: string[]): Promise<void>;
  unlock(): void;
}

export class MatchFullscreen {
  private readonly keyboard = (navigator as Navigator & { keyboard?: Partial<KeyboardLock> }).keyboard;
  private readonly root: HTMLElement;
  private readonly capture: () => void;
  private togglePending = false;
  private keyboardRequested = false;

  constructor(root: HTMLElement, capture: () => void, signal: AbortSignal) {
    this.root = root;
    this.capture = capture;
    document.addEventListener("fullscreenchange", this.changed, { signal });
    signal.addEventListener("abort", this.releaseKeyboard, { once: true });
  }

  async toggle(): Promise<void> {
    if (this.togglePending || (!document.fullscreenElement && !this.root.requestFullscreen)) return;
    try {
      // Fullscreen spends the activation that Pointer Lock may need.
      this.capture();
      this.togglePending = true;
      if (document.fullscreenElement) await document.exitFullscreen();
      else await this.root.requestFullscreen();
    } catch {
      this.togglePending = false;
    }
  }

  private readonly changed = (): void => {
    if (document.fullscreenElement === this.root) {
      if (!this.keyboardRequested && typeof this.keyboard?.lock === "function") {
        this.keyboardRequested = true;
        // The browser keeps its own long-press escape even when it grants the lock.
        void this.keyboard.lock(["Escape"]).catch(() => {});
      }
    } else {
      this.releaseKeyboard();
    }
    if (this.togglePending) {
      this.togglePending = false;
      this.capture();
    }
  };

  private readonly releaseKeyboard = (): void => {
    if (!this.keyboardRequested) return;
    this.keyboardRequested = false;
    this.keyboard?.unlock?.();
  };
}
