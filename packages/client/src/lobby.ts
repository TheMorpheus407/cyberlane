import type { AutomationLevelName, FigureId, ModeInfo, RoomInfo, ServerMessage } from "@cyberlane/protocol";
import { isFigure } from "@cyberlane/protocol";
import type { Matchmaking } from "./account/matchmaking.ts";
import { resultText } from "./account/matchmaking.ts";
import { mountAccountPanel } from "./account/panel.ts";
import type { KeyMap } from "./keybindings.ts";
import type { Net } from "./net.ts";
import type { Settings } from "./settings.ts";
import { el } from "./menu/dom.ts";
import { renderHome } from "./menu/home.ts";
import { renderOperatives } from "./menu/operative.ts";
import { operativeModel } from "./menu/operativeModel.ts";
import { homeModel, playModel } from "./menu/playModel.ts";
import { renderRoom } from "./menu/room.ts";
import { PresetSection } from "./presets/menuPanel.ts";
import { roomModel } from "./menu/roomModel.ts";
import { renderHeader, renderTiles } from "./menu/shell.ts";
import type { MenuTile } from "./menu/shell.ts";
import type { ScriptKeys } from "./scripts/scriptKeys.ts";
import { VoicePreview } from "./menu/voice.ts";

const NAME = "cyberlane.name";
const FIGURE = "cyberlane.figure.v1";
const BOTS = "cyberlane.bots.v1";

const ERRORS: Record<string, string> = {
  unknownRoom: "There is no room with this code.",
  roomFull: "This room is full.",
  serverFull: "The server is full.",
  seatTaken: "That seat is taken.",
  notHost: "Only the host can do that.",
  noHumans: "Take a seat before you start.",
  notInLobby: "The match is already running.",
  version: "This page is older than the server. Reload it.",
  queueRoom: "This match was made by the queue. Its seats are fixed.",
  scriptLevel: "This room’s automation level does not permit that script package.",
};
const MATCHMAKING_ERRORS = new Set(["accountRequired", "badTicket", "inRoom", "inQueue", "notQueued", "unknownMode", "unknownParty", "partyFull", "notLeader", "partyTooLarge", "partyNotReady"]);

import type { AnnouncerVoice } from "./audio/settingsModel.ts";

interface LobbyOptions {
  settings: Settings;
  keys: KeyMap;
  onSound(settings: Settings): void;
  onPreviewAnnouncer?(voice: AnnouncerVoice): void;
  onPreviewOperative?(id: FigureId): void;
  matchmaking: Matchmaking;
  scripts?: HTMLElement;
  /** The key actions of the chosen script package, for the key list. */
  scriptKeys?(): ScriptKeys | null;
}

export class Lobby {
  private room: RoomInfo | null = null;
  private modes: ModeInfo[] = [];
  private status = "";
  private figureSentTo: string | null = null;
  private autoJoin = /^[A-Z]{4}$/i.test(location.hash.slice(1)) ? location.hash.slice(1).toUpperCase() : null;
  private pending: "quick" | "create" | "join" | null = null;
  private readonly draft = { mode: "", map: "" };
  private code = "";
  private readonly open = new Set<MenuTile>();
  private readonly accountRoot = el("div", "lobby-account");
  private readonly queuePicker = el("div", "menu-queue-picker");
  private readonly voice = new VoicePreview();
  private readonly presets = new PresetSection();
  private readonly panel: ReturnType<typeof mountAccountPanel>;
  private readonly root: HTMLElement;
  private readonly net: Net;
  private readonly options: LobbyOptions;
  visible = true;

  constructor(root: HTMLElement, net: Net, options: LobbyOptions) {
    this.root = root;
    this.net = net;
    this.options = options;
    this.panel = mountAccountPanel(this.accountRoot, {
      layout: "lobby",
      matchmaking: options.matchmaking,
      onAccount: (account) => {
        this.net.syncAccount(account !== null);
        this.presets.setAccount(account !== null);
        if (this.visible) this.render();
      },
    });
    this.root.addEventListener("toggle", (event) => {
      const detail = event.target;
      if (detail instanceof HTMLDetailsElement && detail.open && detail.matches(".menu-tile, .menu-tiles .scripts-box")) {
        detail.querySelector("summary")?.scrollIntoView({ block: "nearest" });
      }
    }, true);
    this.render();
  }

  get account() { return this.panel.account(); }
  get name(): string { return localStorage.getItem(NAME) ?? ""; }
  get inRoom(): RoomInfo | null { return this.room; }

  private get figure(): FigureId | null {
    const id = localStorage.getItem(FIGURE);
    return isFigure(id) ? id : null;
  }

  refreshAccount(): void {
    void this.panel.refresh().then(() => {
      if (this.visible) this.render();
    });
  }

  /** Builds the lobby again: the key list then shows the keys of the script package chosen since. */
  refresh(): void {
    if (this.visible) this.render();
  }

  show(): void {
    this.visible = true;
    this.root.classList.remove("hidden");
    this.render();
  }

  hide(): void {
    this.visible = false;
    this.voice.stop();
    this.root.classList.add("hidden");
  }

  onMessage(msg: ServerMessage): void {
    switch (msg.t) {
      case "welcome": {
        this.modes = msg.modes;
        if (this.figure && !this.room) this.net.send({ t: "figure", figure: this.figure });
        if (this.autoJoin && !this.room) {
          this.pending = "join";
          this.net.send({ t: "join", code: this.autoJoin });
          this.autoJoin = null;
        }
        break;
      }
      case "room": {
        const changed = this.room?.code !== msg.room.code;
        this.room = msg.room;
        this.status = "";
        if (changed) {
          this.voice.stop();
          this.root.scrollTop = 0;
          history.replaceState(null, "", `#${msg.room.code}`);
        }
        const figure = this.figure;
        if (figure && msg.room.state === "lobby" && this.figureSentTo !== msg.room.code) {
          this.figureSentTo = msg.room.code;
          this.net.send({ t: "figure", figure });
        }
        if (changed) {
          if (this.pending === "quick" && msg.room.isHost && msg.room.state === "lobby") this.net.send({ t: "start" });
          this.pending = null;
        }
        break;
      }
      case "lobby":
        this.room = null;
        this.figureSentTo = null;
        this.status = "";
        this.voice.stop();
        this.root.scrollTop = 0;
        history.replaceState(null, "", location.pathname + location.search);
        break;
      case "error":
        if (msg.n !== undefined) return;
        this.pending = null;
        if (MATCHMAKING_ERRORS.has(msg.code) && this.net.account) {
          this.open.add("account");
          break;
        }
        this.status = ERRORS[msg.code] ?? msg.detail ?? msg.code;
        break;
      default:
        return;
    }
    if (this.visible) this.render();
  }

  private readonly pick = (id: FigureId): void => {
    localStorage.setItem(FIGURE, id);
    this.net.send({ t: "figure", figure: id });
    this.preview(id);
    if (!this.room) this.render();
  };

  private readonly preview = (id: FigureId): void => {
    if (this.options.onPreviewOperative) this.options.onPreviewOperative(id);
    else this.voice.play(id, this.options.settings);
  };

  private identify(): void {
    if (this.net.account) return;
    const name = this.name.trim() || "Player";
    localStorage.setItem(NAME, name);
    this.net.connect(name);
  }

  private create(mode: string, map: string, quick: boolean): void {
    if (this.pending || this.options.matchmaking.state.queue) return;
    this.pending = quick ? "quick" : "create";
    this.identify();
    this.net.send({ t: "create", mode, map, bots: localStorage.getItem(BOTS) === "default" ? "default" : "programs" });
  }

  private render(): void {
    if (this.net.status === "closed") this.pending = null;
    const focused = document.activeElement;
    const figureFocus = focused instanceof HTMLButtonElement ? focused.dataset.figure : undefined;
    const box = el("div", `lobby-box ${this.room ? "in-room" : "at-home"}`);
    const state = this.options.matchmaking.state;
    const result = state.result ? resultText(state.result) : "";
    const account = this.net.account;
    renderHeader(box, this.net.status, this.net.status === "open" ? "Server online" : this.net.status === "connecting" ? "Connecting…" : "Server offline", !!this.room);
    if (this.status) el("p", "lobby-status ui-alert", box, this.status).setAttribute("role", "status");
    let toolsHost: HTMLElement = box;
    if (this.room) {
      toolsHost = renderRoom(box, roomModel(this.room, this.modes), {
        pick: this.pick,
        preview: this.preview,
        configure: (mode, map, bots, automation) => this.configure(mode, map, bots, automation),
        seat: (seat) => this.net.send({ t: "seat", seat }),
        start: () => this.net.send({ t: "start" }),
        leave: () => this.net.send({ t: "leave" }),
      }, result);
    } else {
      const play = playModel(this.modes, this.draft);
      renderHome(box, homeModel(play, {
        name: account ? this.account?.displayName ?? this.net.serverName : this.name,
        code: this.code, signedIn: account, searching: state.queue !== null,
        displaced: this.net.displaced, hasProfile: !!this.account, result,
      }), {
        name: (name) => localStorage.setItem(NAME, name),
        code: (code) => { this.code = code; },
        mode: (mode) => {
          this.draft.mode = mode;
          return playModel(this.modes, this.draft);
        },
        map: (map) => { this.draft.map = map; },
        create: (mode, map) => this.create(mode, map, false),
        quick: () => { if (play.quick) this.create(play.quick.mode, play.quick.map, true); },
        join: () => {
          if (this.pending) return;
          this.pending = "join";
          this.identify();
          this.net.send({ t: "join", code: this.code.trim().toUpperCase() });
        },
        queue: () => {
          const accountTile = box.querySelector<HTMLDetailsElement>(".menu-tile-account");
          if (accountTile) {
            accountTile.open = true;
            this.open.add("account");
            accountTile.scrollIntoView({ block: "start" });
            accountTile.querySelector<HTMLElement>("[data-input=queue-mode]")?.focus({ preventScroll: true });
          }
        },
        reconnect: () => this.net.reconnect(),
      });
    }

    this.queuePicker.replaceChildren();
    if (!this.room && account) renderOperatives(this.queuePicker, operativeModel(this.figure, state.queue !== null), this.pick, this.preview, "Operative for matchmaking");
    const shelf = renderTiles(toolsHost, {
      account: this.accountRoot, scripts: this.options.scripts, settings: this.options.settings, keys: this.options.keys,
      scriptKeys: this.options.scriptKeys?.() ?? null,
      open: this.open, identity: this.account?.displayName ?? "Passkeys & profile",
      change: (name, open) => open ? this.open.add(name) : this.open.delete(name),
      sound: (settings) => {
        this.options.onSound(settings);
        this.voice.apply(settings);
      },
      previewAnnouncer: (voice) => this.options.onPreviewAnnouncer?.(voice),
    });
    shelf.querySelector(".menu-tile-account .menu-tile-body")?.append(this.queuePicker);
    this.presets.setFigure(this.figure);
    shelf.append(this.presets.element);
    this.root.replaceChildren(box);
    if (focused instanceof HTMLElement && this.root.contains(focused)) focused.focus({ preventScroll: true });
    else if (figureFocus && isFigure(figureFocus)) box.querySelector<HTMLElement>(`[data-figure="${figureFocus}"]`)?.focus({ preventScroll: true });
  }

  private configure(mode: string, map: string, bots?: "default" | "programs", automation?: AutomationLevelName): void {
    const validMaps = this.modes.find((item) => item.id === mode)?.maps;
    if (bots) localStorage.setItem(BOTS, bots);
    this.net.send({ t: "config", mode, map: !validMaps || validMaps.includes(map) ? map : validMaps[0] ?? map, bots, automation });
  }
}
