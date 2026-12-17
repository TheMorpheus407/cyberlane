// The client's life outside the picture of a match: the reference of native/client/session/session and loading.
// What packages/client/src/main.ts, lobby.ts and game/loading/matchLoader.ts do between them, without a page:
// which screen is up, home and room, the start of a match, loading with the common start of protocol 9, the
// reconnect into a running match, the way back to the room.
//
// Loading differs from the browser on purpose. The browser counts bytes it downloads; an installed game has none
// to download. The drawing side says how far it is with the LoadingProgress intent (models and sounds in memory,
// the world built, frames warmed, frame times settled), and the bar is loadingModel.ts's loadProgress over those
// parts with the download's share following the models. The words to the server are matchLoader.ts's: progress at
// most every 250 ms and only when the whole percent changed, `ready` repeated until the server has it, the clock
// anchored on the end of the countdown.
import { SettingsDesk } from "./desk.ts";
import type { AudioSettings } from "../../../packages/client/src/audio/settingsModel.ts";
import type { Action } from "../../../packages/client/src/keybindings.ts";
import type { ClientMessage, MatchLoading, MatchStart, ModeInfo, RoomInfo, ServerMessage } from "@cyberlane/protocol";
import { FIGURES, isFigure } from "@cyberlane/protocol";
import type { LoadParts, OwnLoading } from "../../../packages/client/src/game/loading/loadingModel.ts";
import { loadDetail, loadingScreen, loadProgress } from "../../../packages/client/src/game/loading/loadingModel.ts";
import type { Connection } from "./connection.ts";
import { FrameBuilder } from "./frame.ts";
import { FIRST_CAST_GUIDE_KEY, Guides, MOVE_GUIDE_KEY, type GuideProgress } from "./guides.ts";
import { Interface, setKeyLabels, plain } from "./interface.ts";
import { operativeModel as figurePicker } from "../../../packages/client/src/menu/operativeModel.ts";
import { homeModel, playModel } from "../../../packages/client/src/menu/playModel.ts";
import { roomModel } from "../../../packages/client/src/menu/roomModel.ts";
import { Match, type MatchSettings } from "./match.ts";
import { BuildOrders } from "./orders.ts";
import type { Store } from "./connection.ts";

/** The seam's intents this file takes (native/client/view/intents.h), written as `{ type, ...fields }`. */
export type PlayerIntent = Record<string, unknown>;

/** Which intent it is: the name of its struct in intents.h. */
export function intentType(i: PlayerIntent): string {
  return String(i.type);
}

export type Screen = "Boot" | "Home" | "Room" | "Loading" | "Match" | "Result";

/** Frames behind the screen before it may end (matchLoader.ts WARM_FRAMES). */
const WARM_FRAMES = 12;
/** The own progress goes to the server at most this often (matchLoader.ts REPORT_MS). */
const REPORT_MS = 250;

const ERRORS: Record<string, string> = {
  unknownRoom: "There is no room with this code.",
  roomFull: "This room is full.",
  serverFull: "The server is full.",
  seatTaken: "That seat is taken.",
  notHost: "Only the host can do that.",
  noHumans: "Take a seat before you start.",
  notInLobby: "The match is already running.",
  version: "This game is older than the server. Update it.",
  queueRoom: "This match was made by the queue. Its seats are fixed.",
  scriptLevel: "This room’s automation level does not permit that script package.",
};

/** lobby.ts FIGURE: the Operative last picked, kept for later rooms and quick matches. */
export const FIGURE_KEY = "cyberlane.figure.v1";

/** guide/guideProgress.ts: a step of the guides, remembered in the store under the browser's key and in this session. */
class StoredProgress implements GuideProgress {
  private readonly store: Store;
  private readonly key: string;
  private completedHere = false;

  constructor(store: Store, key: string) {
    this.store = store;
    this.key = key;
  }

  completed(): boolean {
    if (this.completedHere) return true;
    return this.store.get(this.key) === "1";
  }

  complete(): void {
    this.completedHere = true;
    this.store.set(this.key, "1");
  }
}

export class Session {
  screen: Screen = "Boot";
  room: RoomInfo | null = null;
  modes: ModeInfo[] = [];
  status = "";
  match: Match | null = null;
  start: MatchStart | null = null;
  name = "Player";
  code = "";
  readonly draft = { mode: "", map: "" };
  /**
   * The match's start is heard with the screen Match (AudioDirector.matchSeen): its horn, the announcer's call and
   * the own figure's line. False by default, as the browser whose first view and loading end came close together; the
   * engine's seam sets it, because its loading screen stands for seconds after the first view.
   */
  startWaitsForScreen = false;

  private readonly net: Connection;
  private readonly store: Store;
  /** The player's settings and key bindings (settings.ts, keybindings.ts), kept in the store. */
  readonly desk: SettingsDesk;
  /** What the match reads of them; rewritten when a setting changes, so a running match follows. */
  private readonly settings: MatchSettings;
  /** The sound settings as the match's sound reads them; rewritten with the others. */
  private readonly sound: AudioSettings;
  private builder: FrameBuilder | null = null;
  private iface: Interface | null = null;
  private readonly orders: BuildOrders;
  private readonly moveGuideProgress: GuideProgress;
  private readonly firstCastProgress: GuideProgress;
  private pending: "quick" | "create" | "join" | null = null;
  private figure: string | null = null;
  private figureSentTo: string | null = null;
  private bots: "default" | "programs" = "programs";
  // ---- Loading (matchLoader.ts)
  private loading: MatchLoading | null = null;
  private loadingAt = 0;
  private readonly own: OwnLoading = { progress: 0, ready: false, detail: "" };
  private parts: LoadParts | null = null;
  private reportedAt = -Infinity;
  private readySent = false;
  private clockSet = false;
  private sawLoading = false;

  constructor(net: Connection, store: Store) {
    this.net = net;
    this.store = store;
    this.desk = new SettingsDesk(store);
    const stored = this.desk.settings();
    this.settings = { attackMoveClick: stored.attackMoveClick, lastHitMarker: stored.lastHitMarker };
    this.sound = {
      masterVolume: stored.masterVolume,
      sfxVolume: stored.sfxVolume,
      announcerVolume: stored.announcerVolume,
      voiceVolume: stored.voiceVolume,
      musicVolume: stored.musicVolume,
      muted: stored.muted,
      mixPreset: stored.mixPreset,
      announcer: stored.announcer,
      monoAudio: stored.monoAudio,
      subtitles: stored.subtitles,
      subtitleScale: stored.subtitleScale,
      visualCues: stored.visualCues,
      moreLines: stored.moreLines,
    };
    const desk = this.desk;
    setKeyLabels((action: string) => desk.label(action as Action));
    this.orders = new BuildOrders(store, null);
    this.moveGuideProgress = new StoredProgress(store, MOVE_GUIDE_KEY);
    this.firstCastProgress = new StoredProgress(store, FIRST_CAST_GUIDE_KEY);
    // lobby.ts `get figure()`: the Operative picked in an earlier visit, if it is one.
    const picked = store.get(FIGURE_KEY);
    if (isFigure(picked)) this.figure = picked;
    this.followFigure();
    // Build orders saved while the menu knew no Operative were in force for none; the first that fits is, once.
    this.orders.adoptUnchosen();
  }

  /**
   * The build orders' tile is for the Operative the player plays next: the own pick, else the one the room gives the
   * own seat, else the one the server gives a seat without a pick in a quick match (the first of FIGURES).
   */
  private followFigure(): void {
    let next: string | null = this.figure;
    const room = this.room;
    if (!next && room && room.you !== null) next = room.seats.find((s) => s.seat === room.you)?.figure ?? null;
    if (!next) next = FIGURES[0];
    this.orders.setFigure(next);
  }

  /** main.ts, the listener on the connection: every message of the server, in order. */
  onMessage(msg: ServerMessage, now: number): void {
    if (msg.t === "start") {
      const g = this.match;
      if (g && !g.ended && g.match.seat === msg.match.seat && g.match.mapId === msg.match.mapId) g.onMessage(msg, now); // reconnect into the same match
      else this.startMatch(msg.match);
    } else if (msg.t === "loading") {
      this.loading = msg.loading;
      this.loadingAt = now;
      this.sawLoading = true;
    } else if (msg.t === "view" || msg.t === "ack" || (msg.t === "error" && msg.n !== undefined)) {
      this.match?.onMessage(msg, now);
      if (msg.t === "ack") this.iface?.onAck(msg.n, msg.q);
      else if (msg.t === "error" && msg.n !== undefined) this.iface?.onRefused(msg.n, now);
    }
    this.lobby(msg);
  }

  /** lobby.ts onMessage. */
  private lobby(msg: ServerMessage): void {
    switch (msg.t) {
      case "welcome":
        this.modes = msg.modes;
        if (this.screen === "Boot") this.screen = "Home";
        if (this.figure && !this.room) this.net.send({ t: "figure", figure: this.figure } as ClientMessage);
        break;
      case "room": {
        const changed = this.room?.code !== msg.room.code;
        this.room = msg.room;
        this.followFigure();
        this.status = "";
        if (this.screen === "Home" || this.screen === "Boot") this.screen = "Room";
        const figure = this.figure;
        if (figure && msg.room.state === "lobby" && this.figureSentTo !== msg.room.code) {
          this.figureSentTo = msg.room.code;
          this.net.send({ t: "figure", figure } as ClientMessage);
        }
        if (changed) {
          if (this.pending === "quick" && msg.room.isHost && msg.room.state === "lobby") this.net.send({ t: "start" });
          this.pending = null;
        }
        break;
      }
      case "lobby":
        this.room = null;
        this.followFigure();
        this.figureSentTo = null;
        this.status = "";
        if (this.screen === "Room") this.screen = "Home";
        break;
      case "error":
        if (msg.n !== undefined) return;
        this.pending = null;
        this.status = ERRORS[msg.code] ?? msg.detail ?? msg.code;
        break;
      default:
        return;
    }
  }

  /** The settings as the match and the interface read them, after the desk took a change and at a match's start. */
  private applySettings(): void {
    const s = this.desk.settings();
    this.settings.attackMoveClick = s.attackMoveClick;
    this.settings.lastHitMarker = s.lastHitMarker;
    this.sound.masterVolume = s.masterVolume;
    this.sound.sfxVolume = s.sfxVolume;
    this.sound.announcerVolume = s.announcerVolume;
    this.sound.voiceVolume = s.voiceVolume;
    this.sound.musicVolume = s.musicVolume;
    this.sound.muted = s.muted;
    this.sound.mixPreset = s.mixPreset;
    this.sound.announcer = s.announcer;
    this.sound.monoAudio = s.monoAudio;
    this.sound.subtitles = s.subtitles;
    this.sound.subtitleScale = s.subtitleScale;
    this.sound.visualCues = s.visualCues;
    this.sound.moreLines = s.moreLines;
    if (this.iface) {
      this.iface.damageNumbers = s.damageNumbers;
      this.iface.reducedMotion = s.reducedMotion;
      this.iface.ultimateCutIn = s.ultimateCutIn;
    }
  }

  /** main.ts startGame. */
  private startMatch(start: MatchStart): void {
    this.start = start;
    this.match = new Match(start, this.net, this.settings);
    this.match.guides = new Guides(start.map, start.team, this.match.nav, this.moveGuideProgress, this.firstCastProgress, this.desk.label("shop"));
    this.builder = new FrameBuilder(start);
    this.orders.setFigure(start.roster[start.seat]?.figure ?? null);
    this.iface = new Interface(start, this.match, this.orders, this.sound);
    this.applySettings();
    this.screen = "Loading";
    this.loading = null;
    this.own.progress = 0;
    this.own.ready = false;
    this.own.detail = "";
    this.parts = null;
    this.reportedAt = -Infinity;
    this.readySent = false;
    this.clockSet = false;
    this.sawLoading = false;
  }

  /** main.ts leaveGame. */
  private leaveMatch(): void {
    if (this.match && !this.match.ended) this.net.send({ t: "leave" });
    else if (this.room?.kind === "queue") this.net.send({ t: "leave" });
    this.match = null;
    this.builder = null;
    this.iface = null;
    this.start = null;
    this.screen = this.room ? "Room" : "Home";
  }

  private identify(now: number): void {
    if (this.net.account) return;
    this.net.connect(this.name.trim() || "Player", now);
  }

  private create(mode: string, map: string, quick: boolean, now: number): void {
    if (this.pending) return;
    this.pending = quick ? "quick" : "create";
    this.identify(now);
    this.net.send({ t: "create", mode, map, bots: this.bots } as ClientMessage);
  }

  /** Something the player did. Match intents go to the match; the rest is home, room and loading. */
  intent(i: PlayerIntent, now: number): void {
    // Settings and key bindings are changed on every screen, also with the shop open.
    if (this.desk.intent(i)) {
      this.applySettings();
      return;
    }
    const m = this.match;
    // Build orders: the tile of the menu, and its editor, which is the shop's sheet with endless Credits.
    if (this.orders.intent(i, now)) return;
    switch (intentType(i)) {
      // ---- Outside a match (lobby.ts, the actions of renderHome and renderRoom)
      case "SetName":
        this.name = String(i.name);
        return;
      case "SetCode":
        this.code = String(i.code);
        return;
      case "ChooseMode":
        this.draft.mode = String(i.id);
        return;
      case "ChooseMap":
        this.draft.map = String(i.id);
        return;
      case "CreateRoom":
      case "QuickPlay": {
        const mode = this.modes.find((x) => x.id === this.draft.mode) ?? this.modes[0];
        if (!mode) return;
        const map = mode.maps.includes(this.draft.map) ? this.draft.map : mode.maps[0];
        this.create(mode.id, map, intentType(i) === "QuickPlay", now);
        return;
      }
      case "JoinRoom":
        if (this.pending) return;
        this.pending = "join";
        this.identify(now);
        this.net.send({ t: "join", code: this.code.trim().toUpperCase() });
        return;
      case "Reconnect":
        this.net.reconnect(now);
        return;
      case "RoomConfigure": {
        const mode = String(i.mode);
        const map = String(i.map);
        const validMaps = this.modes.find((item) => item.id === mode)?.maps;
        const bots = i.bots === "default" || i.bots === "programs" ? i.bots : undefined;
        if (bots) this.bots = bots;
        this.net.send({ t: "config", mode, map: !validMaps || validMaps.includes(map) ? map : (validMaps[0] ?? map), bots, automation: i.level ? i.level : undefined } as ClientMessage);
        return;
      }
      case "RoomSeatTake":
        this.net.send({ t: "seat", seat: (i.id as number) < 0 ? null : (i.id as number) } as ClientMessage);
        return;
      case "RoomFigure":
        this.figure = String(i.id);
        // lobby.ts pick: the figure is the player's for later rooms and quick matches as well.
        this.store.set(FIGURE_KEY, this.figure);
        this.followFigure();
        this.net.send({ t: "figure", figure: this.figure } as ClientMessage);
        return;
      case "RoomStart":
        this.net.send({ t: "start" });
        return;
      case "RoomLeave":
        this.net.send({ t: "leave" });
        return;
      case "LeaveMatch":
        this.leaveMatch();
        return;
      case "LoadingProgress":
        this.progress(i, now);
        return;
      default:
        break;
    }
    if (!m) return;
    if (this.iface?.intent(i, now)) return;
    // While the shop is open the field takes no orders (input.ts, suspended).
    if (this.iface?.shopOpen && intentType(i) !== "Pointer" && intentType(i) !== "ShiftLayer") return;
    const v2 = (p: unknown) => p as { x: number; y: number };
    switch (intentType(i)) {
      case "Pointer":
        m.setPointer(v2(i.ground).x, v2(i.ground).y, (i.hovered as number) < 0 ? null : (i.hovered as number), i.onMap !== false);
        return;
      case "MoveTo":
        m.moveTo(v2(i.pos).x, v2(i.pos).y, i.held === true, now);
        return;
      case "AttackUnit":
        m.attackUnit(i.target as number, now, i.pos === undefined ? null : v2(i.pos));
        return;
      case "AttackMoveTo":
        m.attackMoveTo(v2(i.pos).x, v2(i.pos).y, (i.target as number) < 0 ? null : (i.target as number), now);
        return;
      case "Stop":
        m.stop(now);
        return;
      case "AttackMoveMode":
        m.attackMoveMode(i.on !== false);
        return;
      case "ProgramDown":
        m.programDown(i.slot as number, String(i.key ?? ""), String(i.shopKey ?? ""), now);
        return;
      case "ProgramUp":
        m.programUp(i.slot as number, now);
        return;
      case "CancelAim":
        m.cancel(now);
        return;
      case "UplinkKey":
        m.uplinkKey(now);
        return;
      case "ShiftLayer":
        m.shiftHeld = i.held === true;
        return;
      case "MinimapMove":
        m.minimapMove(v2(i.pos).x, v2(i.pos).y, now);
        return;
      default:
        return;
    }
  }

  /** matchLoader.ts parts and advance: what the drawing side reported becomes the own progress. */
  private progress(i: PlayerIntent, now: number): void {
    void now;
    if (this.own.ready) return;
    const n = (k: string) => Number(i[k] ?? 0);
    const models = { done: n("modelsDone"), total: n("modelsTotal") };
    const parts: LoadParts = {
      bytes: { received: models.done, expected: models.total, kept: 0 },
      models,
      sounds: n("soundsDone") >= n("soundsTotal"),
      built: n("built") >= 1,
      frames: { done: Math.min(WARM_FRAMES, Math.round(n("warm") * WARM_FRAMES)), total: WARM_FRAMES },
      settled: i.settled === true,
    };
    this.parts = parts;
    // Never backwards.
    this.own.progress = Math.max(this.own.progress, loadProgress(parts));
    this.own.detail = loadDetail(parts, 0);
    if (this.own.progress >= 1 || i.ready === true) {
      this.own.progress = 1;
      this.own.ready = true;
    }
  }

  /** matchLoader.ts tell: tells the server what it does not know yet; after a reconnect it has forgotten the seat's state. */
  private tell(now: number): void {
    const start = this.start;
    const m = this.match;
    if (!start || !m) return;
    const s = this.loading;
    if (this.own.ready) {
      if (s && !s.ready[start.seat] && (!this.readySent || now - this.reportedAt >= REPORT_MS)) {
        this.net.send({ t: "ready" } as ClientMessage);
        this.readySent = true;
        this.reportedAt = now;
      }
      if (s && s.phase !== "loading" && !this.clockSet) {
        this.clockSet = true;
        if (s.phase === "countdown") m.startClock(this.loadingAt + s.ms, true);
        else m.startClock(now, false);
      }
      return;
    }
    const known = s ? Math.round(s.progress[start.seat] * 100) : 0;
    if (Math.round(this.own.progress * 100) !== known && now - this.reportedAt >= REPORT_MS) {
      this.net.send({ t: "loading", progress: this.own.progress } as ClientMessage);
      this.reportedAt = now;
    }
  }

  /** One drawn frame: the screen that is up, and what it shows. */
  frame(now: number, seconds: number): Record<string, unknown> {
    const base = { screen: this.screen as string, connected: this.net.status === "open", ping: Math.fround(this.net.stats.rttMs) };
    const m = this.match;
    const start = this.start;
    if (!m || !start || !this.builder) {
      // lobby.ts render: home, or the room the client is in.
      const play = playModel(this.modes, this.draft);
      const home = homeModel(play, { name: this.net.account ? this.net.serverName : this.name, code: this.code, signedIn: this.net.account, searching: false, displaced: this.net.displaced, hasProfile: false, result: "" });
      const connection = this.net.status === "open" ? "Online" : this.net.status === "connecting" ? "Connecting" : "Offline";
      const room = this.room ? { model: plain(roomModel(this.room, this.modes)), picker: plain(figurePicker(this.figure as never, this.room.state !== "lobby" || this.room.you === null, this.room.seats, this.room.you)) } : null;
      const o = this.orders.frame(now);
      return { ...base, settings: this.desk.model(), delta: seconds, home: { connection, model: plain(home), error: this.status }, room, orders: plain(o.orders), orderEditor: plain(o.orderEditor), shop: o.shop ? plain(o.shop) : null };
    }
    // A server that speaks no loading (protocol 8) starts the clock with the first view.
    if (!this.sawLoading && m.latest && !this.clockSet) {
      this.clockSet = true;
      this.own.ready = true;
      m.startClock(now, false);
    }
    this.tell(now);
    const shown = loadingScreen(start, this.loading, this.loadingAt, this.own, now);
    const fr = m.step(now, seconds * 1000);
    const loading = {
      phase: !this.loading || this.loading.phase === "loading" ? "Loading" : this.loading.phase === "countdown" ? "Countdown" : "Go",
      map: shown.mapId,
      mapName: shown.map,
      mode: shown.mode,
      seats: shown.teams.flatMap((t) => t.seats.map((s) => ({ seat: s.seat, name: s.name, figure: s.figure, team: t.team, relation: t.own ? "Ally" : "Enemy", progress: Math.fround(s.percent / 100), ready: s.state === "ready" || s.state === "bot", own: s.you, bot: s.state === "bot", late: s.state === "late", label: s.label }))),
      status: shown.status,
      joiningLate: !this.own.ready && this.loading !== null && this.loading.phase !== "loading",
    };
    if (m.live && this.screen === "Loading" && !shown.visible) this.screen = "Match";
    if (m.ended && this.screen === "Match") this.screen = "Result";
    if (!fr) return { ...base, settings: this.desk.model(), screen: this.screen, delta: seconds, loading };
    const frame = this.builder.build(m, fr, seconds, this.net.stats.rttMs, this.net.status === "open");
    // matchBridge.ts syncUplink: the channel's loop and the sounds of its start, break, departure and arrival.
    if (this.iface) this.iface.audio.syncUplink(now, this.builder.uplinkChannels, this.builder.uplinkTransitions);
    if (this.iface) this.iface.audio.matchSeen = !this.startWaitsForScreen || this.screen === "Match" || this.screen === "Result";
    const parts = this.iface ? this.iface.frame(fr, now) : {};
    const o = this.orders.frame(now);
    return { ...frame, ...parts, settings: this.desk.model(), orders: plain(o.orders), orderEditor: plain(o.orderEditor), screen: this.screen, loading };
  }
}
