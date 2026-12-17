import type { TeamName } from "@cyberlane/protocol";
import type { Banner } from "./announcementsModel.ts";
import { el, setText } from "./dom.ts";
import { icon } from "./icons.ts";
import type { KillFeedModel } from "./killFeedModel.ts";
import { portrait } from "./portrait.ts";
import type { TransientLayoutView } from "./transientLayoutView.ts";

export class Feedback {
  private readonly banner: HTMLElement;
  private readonly bannerText: HTMLElement;
  private readonly message: HTMLElement;
  private readonly feed: HTMLElement;
  private readonly timers = new Map<HTMLElement, number>();

  constructor(layout: TransientLayoutView) {
    this.banner = el("div", "hud-banner hud-frame");
    this.banner.setAttribute("role", "status");
    this.banner.appendChild(icon("flag"));
    this.bannerText = el("span", "hud-banner-text", this.banner);
    layout.mount("banner", this.banner, () => this.banner.classList.contains("show"));
    this.message = el("div", "hud-toast hud-frame");
    this.message.setAttribute("role", "status");
    layout.mount("toast", this.message, () => this.message.classList.contains("show"));
    this.feed = el("div", "hud-feed");
    this.feed.setAttribute("aria-label", "Takedowns");
    layout.mount("killFeed", this.feed, () => this.feed.childElementCount > 0);
  }

  private lastMsg: string | null = null;
  private lastMsgShown: boolean | null = null;
  private lastBannerText: string | null = null;
  private lastBannerTeam: string | null = null;
  private lastBannerShown: boolean | null = null;

  drawMessage(text: string, clearText = false): void {
    const shown = !!text;
    if ((text || clearText) && text !== this.lastMsg) {
      this.lastMsg = text;
      setText(this.message, text);
    }
    if (shown !== this.lastMsgShown) {
      this.lastMsgShown = shown;
      this.message.classList.toggle("show", shown);
      this.message.setAttribute("aria-hidden", String(!shown));
    }
  }

  drawBanner(banner: Banner | null): void {
    const shown = banner !== null;
    if (banner) {
      if (banner.text !== this.lastBannerText) {
        this.lastBannerText = banner.text;
        setText(this.bannerText, banner.text);
      }
      const team = banner.team ?? "";
      if (team !== this.lastBannerTeam) {
        this.lastBannerTeam = team;
        this.banner.dataset.team = team;
      }
    }
    if (shown !== this.lastBannerShown) {
      this.lastBannerShown = shown;
      this.banner.classList.toggle("show", shown);
      this.banner.setAttribute("aria-hidden", String(!shown));
    }
  }

  kill(model: KillFeedModel, own: TeamName): void {
    const row = el("div", `feed-row hud-frame team-${model.victim.team ?? own}`);
    const person = (p: KillFeedModel["victim"]) => {
      const box = el("span", `feed-player${p.team ? ` team-${p.team}` : ""}`, row);
      if (p.figure) portrait(box, p.figure);
      const name = el("span", "feed-name", box, p.name);
      name.title = p.name;
    };
    person(model.attacker);
    row.appendChild(icon("close"));
    person(model.victim);
    if (model.assists) el("span", "feed-assist", row, `+${model.assists}`);
    this.feed.prepend(row);
    this.timers.set(row, window.setTimeout(() => this.remove(row), 7500));
    const last = this.feed.lastElementChild;
    if (this.timers.size > 4 && last instanceof HTMLElement) this.remove(last);
  }

  private remove(row: HTMLElement): void {
    window.clearTimeout(this.timers.get(row));
    this.timers.delete(row);
    row.remove();
  }

  dispose(): void {
    for (const row of this.timers.keys()) this.remove(row);
  }
}
