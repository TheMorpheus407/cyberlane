import type { MatchStart, PlayerView, ViewEvent } from "@cyberlane/protocol";
import { RecapPanel } from "./hud/deathRecap.ts";
import { recapModel, recentHits, type Hit } from "./hud/recapModel.ts";

export class DeathRecap {
  private readonly panel: RecapPanel;
  private readonly match: MatchStart;
  private hits: Hit[] = [];
  private offline = false;
  private wasAlive = true;
  last: { killer: string; rows: Hit[] } | null = null;

  constructor(parent: HTMLElement, match: MatchStart) {
    this.match = match;
    this.panel = new RecapPanel(parent);
  }

  record(view: PlayerView, events: ViewEvent[]): void {
    if (this.wasAlive || view.self.alive || events.some((ev) => ev.type === "damage" && ev.target === view.self.id)) {
      const previous = view.self.alive && !this.wasAlive ? [] : this.hits;
      this.hits = recentHits(previous, view, this.match.roster, events, this.match.tickRate);
    }
    this.wasAlive = view.self.alive;
  }

  update(view: PlayerView, killer: string | null): void {
    if (!view.self.alive && !this.offline) {
      this.offline = true;
      this.last = { killer: killer ?? "", rows: this.hits.slice() };
      this.panel.identify(killer);
      this.panel.draw(recapModel(this.hits, view.tick, this.match.tickRate));
      this.panel.show(true);
      return;
    }
    if (view.self.alive && this.offline) {
      this.offline = false;
      this.panel.show(false);
      return;
    }
    if (!this.offline || !this.last) return;
    if (killer && !this.last.killer) {
      this.last.killer = killer;
      this.panel.identify(killer);
    }
    // A rendered death can lead the last view carrying its damage events.
    if (!this.wasAlive && this.hits.at(-1) !== this.last.rows.at(-1)) {
      this.last.rows = this.hits.slice();
      this.panel.draw(recapModel(this.hits, view.tick, this.match.tickRate));
    }
  }

  dismiss(): boolean {
    return this.panel.dismiss();
  }

  dispose(): void {
    this.panel.dispose();
  }
}
