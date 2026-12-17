import "../ui/hud.css";
import "../ui/hud-status.css";
import "../ui/hud-programs.css";
import "../ui/hud-dialogs.css";
import type { MatchStart, PlayerView, TeamName, ViewEvent } from "@cyberlane/protocol";
import { compileRules, respawnDelay } from "@cyberlane/sim";
import type { KeyMap } from "../keybindings.ts";
import { figureLabel } from "../figureTable.ts";
import type { ObjectiveRules } from "./objectives.ts";
import type { VisualSource } from "./hud/actionBarModel.ts";
import { advanceAnnouncements, emptyAnnouncements, objectiveBanners, type Banner, type ObjectiveBannerState } from "./hud/announcementsModel.ts";
import { el, setText } from "./hud/dom.ts";
import { Feedback } from "./hud/feedback.ts";
import { formatClock } from "./hud/formatModel.ts";
import { killFeedModel } from "./hud/killFeedModel.ts";
import { showMessage, visibleMessage, type HudMessage } from "./hud/messageModel.ts";
import { OperativePanel } from "./hud/operativePanel.ts";
import { buffModels, operativeModel, relayModel } from "./hud/operativeModel.ts";
import { Scoreboard, showResult } from "./hud/scoreboard.ts";
import { resultModel, scoreboardModel } from "./hud/scoreboardModel.ts";
import { TeamStrip } from "./hud/teamStrip.ts";
import { teamStripModel } from "./hud/teamsModel.ts";
import { ToolsPanel } from "./hud/toolsPanel.ts";
import type { TransientSurface } from "./hud/transientLayoutModel.ts";
import { TransientLayoutView } from "./hud/transientLayoutView.ts";

interface HudActions {
  backToLobby(): void;
  toggleShop(open?: boolean): void;
  shopOpen(): boolean;
  toggleMenu(): void;
  menuOpen(): boolean;
  visual: VisualSource["of"];
}

export class Hud {
  readonly programs: HTMLElement;
  readonly mapDock: HTMLElement;
  readonly creditAnchor: HTMLElement;
  readonly transients: TransientLayoutView;
  private readonly root: HTMLElement;
  private readonly match: MatchStart;
  private readonly actions: HudActions;
  private readonly strip: TeamStrip;
  private readonly operative: OperativePanel;
  private readonly tools: ToolsPanel;
  private readonly feedback: Feedback;
  private readonly board: Scoreboard;
  private readonly relay: HTMLElement;
  private readonly visuals: VisualSource;
  private readonly rules;
  private readonly observedRespawns = new Map<number, number>();
  private queue = emptyAnnouncements;
  private message: HudMessage | null = null;
  private objectiveState: ObjectiveBannerState = { openCores: null, firstNodeSeen: null };
  private teamView: PlayerView | null = null;
  private boardView: PlayerView | null = null;
  private boardKey = "";
  private lastClockSec = -1;
  private lastSelfRef: PlayerView["self"] | null = null;
  private lastOwnHp = NaN;
  private lastOwnConcealed: boolean | null = null;
  private lastCredits = -1;
  private objectivesView: PlayerView | null = null;
  private lastRelayTeam = "";
  private lastRelayVisible: boolean | null = null;
  ended = false;
  private resultVisible = false;
  private resultTimer: ReturnType<typeof setTimeout> | undefined;

  constructor(root: HTMLElement, match: MatchStart, keys: KeyMap, actions: HudActions) {
    this.root = root;
    this.match = match;
    this.actions = actions;
    this.rules = compileRules(match.balance);
    this.visuals = { of: actions.visual };
    root.classList.add("hud");
    const header = el("div", "hud-header", root);
    this.strip = new TeamStrip(header);
    this.programs = el("div", "hud-programs", root);
    this.transients = new TransientLayoutView(root, header, this.programs);
    this.relay = el("div", "hud-relay hud-frame hidden");
    this.transients.mount("relay", this.relay, () => !this.relay.classList.contains("hidden"));
    const player = match.roster.find((entry) => entry.seat === match.seat);
    this.operative = new OperativePanel(root, player, player ? figureLabel(player.figure) : "Operative");
    this.creditAnchor = this.operative.creditAnchor;
    this.mapDock = el("div", "hud-map-dock", root);
    this.tools = new ToolsPanel(root, keys, () => actions.toggleShop(), () => actions.toggleMenu(), () => this.syncTransients());
    this.feedback = new Feedback(this.transients);
    this.board = new Scoreboard(root, keys.label("scoreboard"));
  }

  observe(view: PlayerView): void {
    const objectives = objectiveBanners(this.objectiveState, view);
    this.objectiveState = objectives.state;
    for (const banner of objectives.banners) this.enqueue(banner);
    for (const event of view.events) {
      if (event.type === "kill") this.observedRespawns.set(event.victimSeat, event.tick + respawnDelay(this.rules, event.tick));
    }
  }

  /** `ownConcealed`: the own figure as the game shows it, hidden from the enemy or not (concealModel.ts). */
  update(view: PlayerView, shown: PlayerView, now: number, affordable: boolean, presented = view, ownHp = presented.self.integrity, ownConcealed = view.self.hidden): void {
    const clockSec = Math.floor(shown.timeSeconds);
    if (clockSec !== this.lastClockSec) {
      this.lastClockSec = clockSec;
      this.strip.drawClock(formatClock(shown.timeSeconds).padStart(5, "0"));
    }
    if (this.teamView !== presented) {
      this.teamView = presented;
      this.strip.draw(teamStripModel(presented, this.match, this.observedRespawns));
    }
    const credits = presented.self.credits;
    if (view.self !== this.lastSelfRef || ownHp !== this.lastOwnHp || ownConcealed !== this.lastOwnConcealed || credits !== this.lastCredits) {
      this.lastSelfRef = view.self;
      this.lastOwnHp = ownHp;
      this.lastOwnConcealed = ownConcealed;
      this.lastCredits = credits;
      this.operative.draw(operativeModel({ ...view.self, integrity: ownHp, hidden: ownConcealed }, credits, this.match.tickRate));
    }
    this.tools.setShop(view.self.canShop, affordable, this.actions.shopOpen());
    this.queue = advanceAnnouncements(this.queue, now);
    this.feedback.drawBanner(this.queue.active?.banner ?? null);
    this.drawMessage(now);
    if (this.board.visible && this.boardView !== view) {
      this.boardView = view;
      const key = JSON.stringify(view.players.map((p) => [p.kills, p.deaths, p.assists, p.lastHits, p.credits, p.buildPrice, p.build]));
      if (key !== this.boardKey) {
        this.boardKey = key;
        this.board.draw(scoreboardModel(view, this.match.roster, this.visuals));
      }
    }
  }

  objectives(view: PlayerView, rules: ObjectiveRules): void {
    if (this.objectivesView === view) return;
    this.objectivesView = view;
    this.operative.drawBuffs(buffModels(view.self, rules));
    const relay = relayModel(view, rules);
    setText(this.relay, relay?.text ?? "");
    const team = relay?.team ?? "";
    if (team !== this.lastRelayTeam) {
      this.lastRelayTeam = team;
      this.relay.dataset.team = team;
    }
    const visible = relay !== null;
    if (visible !== this.lastRelayVisible) {
      this.lastRelayVisible = visible;
      this.relay.classList.toggle("hidden", !visible);
    }
  }

  objectivesReport() {
    return { buffs: this.operative.reportBuffs(), relay: this.relay.textContent ?? "" };
  }

  kill(event: Extract<ViewEvent, { type: "kill" }>, own: TeamName): void {
    this.feedback.kill(killFeedModel(event, this.match.roster), own);
  }

  announce(text: string, team: TeamName | null): void {
    this.enqueue({ text, team, priority: 2 });
  }

  private enqueue(banner: Banner): void {
    this.queue = advanceAnnouncements(this.queue, performance.now(), banner);
    this.feedback.drawBanner(this.queue.active?.banner ?? null);
  }

  private drawMessage(now: number): void {
    const text = visibleMessage(this.message, now);
    const live = typeof this.message?.text === "function";
    this.feedback.drawMessage(text, live);
    if (live && !text) this.message = null;
  }

  toast(text: HudMessage["text"]): void {
    const now = performance.now();
    this.message = showMessage(this.message, text, now);
    this.drawMessage(now);
  }

  scriptHalted(text: string): void {
    const now = performance.now();
    this.message = showMessage(this.message, text, now, 5000, 1);
    this.drawMessage(now);
  }

  setScoreboard(visible: boolean): void {
    this.board.show(visible);
    this.syncTransients();
  }

  transientSurface(): TransientSurface {
    if (this.resultVisible) return "result";
    return this.actions.shopOpen() || this.board.visible || this.actions.menuOpen() || this.tools.helpOpen ? "modal" : "match";
  }

  syncTransients(): void {
    this.transients.sync(this.transientSurface());
  }

  closeHelp(): boolean {
    return this.tools.closeHelp();
  }

  mountMenu(menu: HTMLElement): void {
    this.root.appendChild(menu);
  }

  showEnd(view: PlayerView, delay = 0): void {
    if (this.ended) return;
    this.ended = true;
    this.actions.toggleShop(false);
    this.setScoreboard(false);
    this.closeHelp();
    const reveal = () => {
      this.resultVisible = true;
      showResult(this.root, resultModel(view), scoreboardModel(view, this.match.roster, this.visuals), this.actions.backToLobby);
      this.syncTransients();
    };
    if (delay > 0) this.resultTimer = setTimeout(reveal, delay);
    else reveal();
  }

  dispose(): void {
    clearTimeout(this.resultTimer);
    this.transients.dispose();
    this.feedback.dispose();
    this.root.replaceChildren();
    this.root.classList.remove("hud");
  }
}
