// Whether the own figure is shown as hidden from the enemy, and what the interface says about it. The core tells
// it in every view (`self.hidden`, spec v3 section 7, concealment), a window and a round trip after the fact. An
// own attack or cast is known here in the frame it is given: from then the figure shows as seen for the time the
// core keeps it visible, so that the display flips with the act and not a quarter second later. Pure.

export class ConcealDisplay {
  /** Estimated server tick up to which an own act keeps the figure visible. */
  private exposedUntil = -Infinity;

  /** An own attack left, or an own cast went out, at estimated server tick `est` (a cast adds its wind-up). */
  acted(est: number, revealTicks: number, windupTicks = 0): void {
    this.exposedUntil = Math.max(this.exposedUntil, est + windupTicks + revealTicks);
  }

  /** The own figure after death or a new match: nothing of the last act holds. */
  reset(): void {
    this.exposedUntil = -Infinity;
  }

  /** What the own figure shows at estimated server tick `est`, given the latest view's flag. */
  hidden(serverHidden: boolean, est: number): boolean {
    return serverHidden && est > this.exposedUntil;
  }
}

/** The line under the own Operative's meters: offline first, then hidden, then cover that does not hide it. */
export function concealStatus(alive: boolean, hidden: boolean, inCover: boolean): string {
  if (!alive) return "";
  if (hidden) return "Hidden";
  return inCover ? "Revealed" : "";
}

/**
 * Moves a shown amount (0: in plain sight, 1: fully concealed) towards its target by at most `rate` per second, so
 * that the look fades within about an eighth of a second instead of popping, and never overshoots.
 */
export function approach(current: number, target: number, seconds: number, rate = 8): number {
  const step = Math.max(0, seconds) * rate;
  return current < target ? Math.min(target, current + step) : Math.max(target, current - step);
}
