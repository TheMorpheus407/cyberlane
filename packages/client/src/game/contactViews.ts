// HUD events arrive in 100 ms batches. Keep each batch exactly once and release it at
// its world tick, with a deadline if the interpolation clock stalls after the match.
export class ContactViews<T extends { tick: number }> {
  private readonly pending: { view: T; deadline: number; contact: number }[] = [];
  current: T | null = null;

  push(view: T, now: number, contact = view.tick): void {
    this.pending.push({ view, deadline: now + 220, contact });
  }
  advance(tick: number, now: number, observe: (view: T) => void): void {
    while (this.pending.length) {
      const next = this.pending[0];
      if (next.contact > tick && next.deadline > now && this.current) break;
      this.pending.shift();
      this.current = next.view;
      observe(next.view);
    }
  }
}
