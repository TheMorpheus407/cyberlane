// A room: a code, a mode and map, members, seats, and at most one running match. Free seats are played by the
// mode's default bots, which run in the server behind the same filtered view a remote client receives.
import { join } from "node:path";
import type { AutomationLevelName, BotStyle, ErrorCode, FigureId, MatchStart, RoomInfo, RosterEntry, ScriptClaim, SeatInfo } from "@cyberlane/protocol";
import { automationOfMode, automationWithin, FIGURES } from "@cyberlane/protocol";
import type { ModeData, TeamName } from "@cyberlane/sim";
import type { ContentCatalog } from "./catalog.ts";
import type { LoadingTimes } from "./loading.ts";
import { LoadingGate } from "./loading.ts";
import type { MatchClock, SeatPlan } from "./match.ts";
import { LiveMatch, REAL_CLOCK } from "./match.ts";
import type { Session } from "./session.ts";

export interface RoomServices {
  catalog: ContentCatalog;
  speed: number;
  /** The matches' clock; real time if absent. */
  clock?: MatchClock;
  /** How long a match waits for its players to load, and its countdown (loading.ts). */
  loading: LoadingTimes;
  logDir: string | null;
  nextSeed(): number;
  log(line: string): void;
  maxMembers: number;
  onMatchStart?(room: Room, match: LiveMatch): void;
  onBoundary?(room: Room, match: LiveMatch): void;
  onMatchEnd?(room: Room, match: LiveMatch): void;
  /** A match of a queue room ended or was aborted; called before the room forgets who sat where. */
  onQueueMatchEnd?(room: Room, match: LiveMatch): void;
}

function stamp(d: Date): string {
  const p = (n: number): string => String(n).padStart(2, "0");
  return `${d.getFullYear()}${p(d.getMonth() + 1)}${p(d.getDate())}-${p(d.getHours())}${p(d.getMinutes())}${p(d.getSeconds())}`;
}

/** The Program builds of packages/botclient/src/builds.ts that free seats get with the bot style "programs". */
export const PROGRAM_BOT_ROTATION = ["poke", "burst", "zone", "tank", "assassin", "onhit"];

export class Room {
  modeId: string;
  mapId: string;
  /** Who plays the free seats. */
  bots: BotStyle = "default";
  host: Session | null = null;
  readonly members: Session[] = [];
  /** Who plays which seat. Kept through the match, so that a reconnect finds its seat. */
  seats: (Session | null)[];
  match: LiveMatch | null = null;
  /** The running match's start: who has loaded, the countdown, the clock (kept until the match ends). */
  private loading: LoadingGate | null = null;
  lastWinner: TeamName | "draw" | null = null;
  /** Tokens of the humans seated when the match started, by seat: they get their seat back if they rejoin. */
  private owners: (string | null)[] = [];
  /** The Operative of every seat while a match runs (fixed at the start, so that a reconnect sees the same cast). */
  private matchFigures: FigureId[] = [];
  /**
   * The automation level: what scripts may do in this room (spec v3, section 5). A queue room has the level of its
   * mode (content/modes.json, the server's configuration). A free room starts with the level of its mode, which is
   * "full" in every scripted mode, so scripts are allowed unless the host says otherwise; the host may set any
   * level. The official client keeps to it; the server cannot check it (it cannot tell a hand from a script).
   */
  automation: AutomationLevelName;
  /** The level and the script claims of the running match, fixed at its start. */
  private matchAutomation: AutomationLevelName = "full";
  private matchScripts: (ScriptClaim | null)[] = [];
  /**
   * "custom": opened by a player for free play, never rated. "queue": made by the matchmaker (queue.ts): seats and
   * bots are fixed, nobody is host, the result is booked.
   */
  kind: "custom" | "queue" = "custom";
  /** Queue rooms of a ranked mode. */
  ranked = false;
  /** Queue rooms: the bot type the matchmaker chose per seat (null: a human's seat). */
  fixedBots: (string | null)[] | null = null;
  /** Queue rooms: the tier shown next to a seat's player (ranked modes). */
  seatTiers: (string | null)[] = [];
  /** Account ids of the humans seated when the match started, by seat (null: guest or bot). */
  seatAccounts: (string | null)[] = [];
  /** Seats whose human gave the seat up during the match and has not come back. */
  leftSeats: boolean[] = [];
  /** The session that held each seat last during the match, also after it left (it is told the result). */
  lastOnSeat: (Session | null)[] = [];

  readonly code: string;
  private readonly services: RoomServices;

  constructor(code: string, services: RoomServices, modeId: string, mapId: string) {
    this.code = code;
    this.services = services;
    this.modeId = modeId;
    this.mapId = mapId;
    this.seats = new Array<Session | null>(this.mode.teamSize * 2).fill(null);
    this.automation = automationOfMode(this.mode.automation);
  }

  /** The claim of a seated player as the room shows it: only while it stays within the room's level. */
  private claimOf(s: Session, seat: number): ScriptClaim | null {
    if (this.match) return this.matchScripts[seat] ?? null;
    return s.script && automationWithin(s.script.level, this.automation) ? s.script : null;
  }

  /** A player says which script package their client will run (or none). Only before the match. */
  claimScript(s: Session, script: ScriptClaim | null): ErrorCode | null {
    if (this.match) return "notInLobby";
    if (script && !automationWithin(script.level, this.automation)) {
      // The claim is dropped, so that the room never shows a package its level does not permit.
      s.script = null;
      this.broadcast();
      return "scriptLevel";
    }
    s.script = script;
    this.broadcast();
    return null;
  }

  get mode(): ModeData {
    const m = this.services.catalog.mode(this.modeId);
    if (!m) throw new Error(`unknown mode ${this.modeId}`);
    return m;
  }

  get state(): "lobby" | "running" {
    return this.match ? "running" : "lobby";
  }

  get full(): boolean {
    return this.members.length >= this.services.maxMembers;
  }

  seatOf(s: Session): number | null {
    const i = this.seats.indexOf(s);
    return i === -1 ? null : i;
  }

  private botFor(seat: number): { bot: string; lane: string } {
    const roster = this.mode.defaultBots ?? [];
    const slot = seat % this.mode.teamSize;
    const spec = roster[slot];
    const lane = spec ? spec.lane : (this.services.catalog.load(this.modeId, this.mapId).map.lanes[0]?.id ?? "mid");
    const fixed = this.fixedBots?.[seat];
    if (fixed) return { bot: fixed, lane };
    if (this.bots === "programs") {
      // Decision (M2/M3 merge): Program bots take the Program builds in a fixed rotation; team B starts half-way
      // through it, so that a 1v1 or 2v2 pits different builds against each other.
      const team = seat < this.mode.teamSize ? 0 : 1;
      return { bot: PROGRAM_BOT_ROTATION[(slot + team * 3) % PROGRAM_BOT_ROTATION.length], lane };
    }
    return spec ? { bot: spec.type, lane } : { bot: "laner", lane };
  }

  private teamOf(seat: number): TeamName {
    return seat < this.mode.teamSize ? "A" : "B";
  }

  /**
   * The Operative of every seat. A seated human plays the figure they chose; every other seat (bots, humans without a
   * choice) takes the figures in the order of FIGURES, leaving out those the seated humans chose while there are
   * enough left, so that bots look different from the humans and from each other. Two humans may choose the same.
   */
  figures(): FigureId[] {
    if (this.match) return this.matchFigures.slice();
    const chosen = new Set<FigureId>();
    for (const s of this.seats) if (s?.figure) chosen.add(s.figure);
    const free = FIGURES.filter((f) => !chosen.has(f));
    const rotation = free.length > 0 ? free : FIGURES.slice();
    let k = 0;
    return this.seats.map((s) => s?.figure ?? rotation[k++ % rotation.length]);
  }

  /** A player picks the Operative they play; it follows them to any seat. Only before the match. */
  chooseFigure(s: Session, figure: FigureId): ErrorCode | null {
    if (this.match) return "notInLobby";
    s.figure = figure;
    this.broadcast();
    return null;
  }

  info(viewer: Session): RoomInfo {
    const figures = this.figures();
    const seats: SeatInfo[] = this.seats.map((s, seat) => ({
      seat,
      team: this.teamOf(seat),
      slot: seat % this.mode.teamSize,
      human: s ? this.humanInfo(s, seat) : null,
      ...this.botFor(seat),
      figure: figures[seat],
    }));
    return {
      code: this.code,
      mode: this.modeId,
      map: this.mapId,
      state: this.state,
      hostName: this.host?.name ?? "",
      isHost: this.host === viewer,
      you: this.seatOf(viewer),
      seats,
      watching: this.members.filter((m) => this.seatOf(m) === null).map((m) => m.name),
      lastWinner: this.lastWinner,
      bots: this.bots,
      kind: this.kind,
      ranked: this.ranked,
      automation: this.match ? this.matchAutomation : this.automation,
    };
  }

  private humanInfo(s: Session, seat: number): NonNullable<SeatInfo["human"]> {
    const human: NonNullable<SeatInfo["human"]> = { name: s.name, connected: s.connected };
    if (s.account) human.account = true;
    const tier = this.seatTiers[seat];
    if (this.ranked && s.account && tier) human.tier = tier;
    const script = this.claimOf(s, seat);
    if (script) human.script = script;
    return human;
  }

  broadcast(): void {
    for (const m of this.members) m.send({ t: "room", room: this.info(m) });
  }

  add(s: Session): void {
    if (this.members.includes(s)) return;
    this.members.push(s);
    s.room = this;
    if (!this.host && this.kind === "custom") this.host = s;
    if (this.match) {
      // The seat goes back to the session that held it, or (a new connection of the same player) to its account.
      let seat = this.owners.indexOf(s.token);
      if (seat === -1 && s.account) seat = this.seatAccounts.indexOf(s.account.id);
      if (seat !== -1 && this.seats[seat] === null) {
        this.seats[seat] = s;
        this.owners[seat] = s.token;
        this.leftSeats[seat] = false;
        this.lastOnSeat[seat] = s;
        this.resume(s);
      }
    } else if (this.kind === "custom") {
      this.autoSeat(s);
    }
    this.broadcast();
  }

  /**
   * A new connection of the same account takes over an older session's place: membership, seat, host role. The
   * room never sees the member leave, so a running match goes on and nobody is marked as having left.
   */
  handover(old: Session, s: Session): void {
    const i = this.members.indexOf(old);
    if (i === -1 || this.members.includes(s)) return;
    this.members[i] = s;
    old.room = null;
    s.room = this;
    const seat = this.seats.indexOf(old);
    if (seat !== -1) {
      this.seats[seat] = s;
      if (this.match) {
        this.owners[seat] = s.token;
        this.lastOnSeat[seat] = s;
      }
    }
    if (this.host === old) this.host = s;
    s.encoder.reset();
  }

  /** Queue rooms: puts a member on the seat the matchmaker chose. */
  place(s: Session, seat: number): void {
    if (!this.members.includes(s)) {
      this.members.push(s);
      s.room = this;
    }
    this.seats[seat] = s;
  }

  /** First free seat on the team with fewer humans. */
  private autoSeat(s: Session): void {
    const n = this.mode.teamSize;
    const humans = (team: number): number => this.seats.slice(team * n, team * n + n).filter((x) => x !== null).length;
    const order = humans(0) <= humans(1) ? [0, 1] : [1, 0];
    for (const team of order) {
      for (let i = team * n; i < team * n + n; i++) {
        if (this.seats[i] === null) {
          this.seats[i] = s;
          return;
        }
      }
    }
  }

  remove(s: Session): void {
    const i = this.members.indexOf(s);
    if (i === -1) return;
    this.members.splice(i, 1);
    const seat = this.seatOf(s);
    if (seat !== null) {
      this.seats[seat] = null;
      if (this.match) this.leftSeats[seat] = true;
      this.loading?.drop(seat);
    }
    if (s.room === this) s.room = null;
    if (this.host === s) this.host = this.members.find((m) => m.connected) ?? this.members[0] ?? null;
    this.broadcast();
  }

  configure(by: Session, modeId: string, mapId: string, bots?: BotStyle, automation?: AutomationLevelName): ErrorCode | null {
    if (this.kind === "queue") return "queueRoom";
    if (this.host !== by) return "notHost";
    if (this.match) return "notInLobby";
    const mode = this.services.catalog.mode(modeId);
    if (!mode) return "unknownMode";
    if (!this.services.catalog.has(modeId, mapId)) return "unknownMap";
    if (bots !== undefined) this.bots = bots;
    // The level the host names; a new mode without one brings its own.
    if (automation !== undefined) this.automation = automation;
    else if (modeId !== this.modeId) this.automation = automationOfMode(mode.automation);
    if (modeId === this.modeId && mapId === this.mapId) {
      this.broadcast();
      return null;
    }
    const seated = this.seats.filter((x): x is Session => x !== null);
    this.modeId = modeId;
    this.mapId = mapId;
    this.seats = new Array<Session | null>(this.mode.teamSize * 2).fill(null);
    for (const s of seated) this.autoSeat(s);
    this.broadcast();
    return null;
  }

  takeSeat(s: Session, seat: number | null): ErrorCode | null {
    if (this.kind === "queue") return "queueRoom";
    if (this.match) return "notInLobby";
    if (seat === null) {
      const cur = this.seatOf(s);
      if (cur !== null) this.seats[cur] = null;
      this.broadcast();
      return null;
    }
    if (seat < 0 || seat >= this.seats.length) return "badSeat";
    const holder = this.seats[seat];
    if (holder === s) return null;
    if (holder !== null) return "seatTaken";
    const cur = this.seatOf(s);
    if (cur !== null) this.seats[cur] = null;
    this.seats[seat] = s;
    this.broadcast();
    return null;
  }

  start(by: Session): ErrorCode | null {
    if (this.kind === "queue") return "queueRoom";
    if (this.host !== by) return "notHost";
    if (this.match) return "notInLobby";
    if (!this.seats.some((s) => s !== null)) return "noHumans";
    this.begin();
    return null;
  }

  /** Starts the match with the seats as they are. Queue rooms are started by the matchmaker, others by their host. */
  begin(): void {
    if (this.match) return;
    const content = this.services.catalog.load(this.modeId, this.mapId);
    const seed = this.services.nextSeed();
    const plans: SeatPlan[] = this.seats.map((s, seat) => (s ? { kind: "human" } : { kind: "bot", ...this.botFor(seat) }));
    const logFile = this.services.logDir
      ? join(this.services.logDir, `${this.mapId}-${this.modeId}-${this.code}-${stamp(new Date())}-seed${seed}.log.jsonl`)
      : null;
    const match = new LiveMatch({
      content,
      seed,
      seats: plans,
      speed: this.services.speed,
      ...(this.services.clock ? { clock: this.services.clock } : {}),
      logFile,
      onView: (seat, snapshot, events) => this.seats[seat]?.sendView(snapshot, events),
      onBoundary: (m) => this.services.onBoundary?.(this, m),
      onEnd: (m) => this.ended(m),
      onBotError: (seat, err) => this.services.log(`room ${this.code}: bot on seat ${seat} failed and stopped: ${String(err)}`),
      onError: (err) => this.services.log(`room ${this.code}: match aborted by an internal error: ${err instanceof Error ? (err.stack ?? err.message) : String(err)}`),
    });
    this.matchFigures = this.figures();
    // Level and claims are fixed with the start: what the room showed is what the match is played under.
    this.matchAutomation = this.automation;
    this.matchScripts = this.seats.map((s, seat) => (s ? this.claimOf(s, seat) : null));
    this.match = match;
    this.owners = this.seats.map((s) => (s ? s.token : null));
    this.seatAccounts = this.seats.map((s) => s?.account?.id ?? null);
    this.leftSeats = this.seats.map(() => false);
    this.lastOnSeat = this.seats.slice();
    for (const s of this.seats) s?.encoder.reset();
    for (let seat = 0; seat < this.seats.length; seat++) {
      const s = this.seats[seat];
      if (s) s.send({ t: "start", match: this.matchStart(seat) });
    }
    // The clock waits until the players have loaded (loading.ts); meanwhile they draw the start behind their screens.
    match.showStart();
    const times = this.services.loading;
    this.loading = new LoadingGate(
      plans.map((p) => p.kind === "human"),
      { ...times, countdownMs: times.countdownMs / this.services.speed },
      this.services.clock ?? REAL_CLOCK,
      () => this.sendLoading(),
      () => match.start(),
    );
    this.sendLoading();
    this.broadcast();
    this.services.log(`room ${this.code}: match started (${this.modeId} on ${this.mapId}, seed ${seed}, ${plans.filter((p) => p.kind === "human").length} human)`);
    this.services.onMatchStart?.(this, match);
  }

  private sendLoading(): void {
    const loading = this.loading?.status();
    if (loading) for (const s of this.seats) s?.send({ t: "loading", loading });
  }

  /** A seated player's loading progress (`progress`) or its word that it is ready (`null`). */
  loaded(s: Session, progress: number | null): ErrorCode | null {
    const seat = this.seatOf(s);
    if (seat === null) return "notSeated";
    if (!this.loading) return "notRunning";
    if (progress === null) this.loading.markReady(seat);
    else this.loading.report(seat, progress);
    return null;
  }

  /** What a seated player is told when the match starts, or again after a reconnect. */
  matchStart(seat: number): MatchStart {
    const match = this.match;
    if (!match) throw new Error("no match running");
    const ctx = match.ctx;
    const roster: RosterEntry[] = match.seats.map((plan, i) => {
      const entry: RosterEntry = {
        seat: i,
        team: this.teamOf(i),
        name: plan.kind === "bot" ? `${plan.bot} bot` : (this.seats[i]?.name ?? `Player ${i + 1}`),
        bot: plan.kind === "bot" ? plan.bot : null,
        figure: this.matchFigures[i] ?? FIGURES[i % FIGURES.length],
      };
      const script = this.matchScripts[i];
      if (script) entry.script = script;
      return entry;
    });
    return {
      modeId: this.modeId,
      mapId: this.mapId,
      seat,
      team: this.teamOf(seat),
      tickRate: ctx.rules.tickRate,
      windowTicks: ctx.windowTicks,
      map: ctx.map,
      balance: ctx.balance,
      mode: ctx.mode,
      roster,
      pricing: match.content.pricing,
      automation: this.matchAutomation,
    };
  }

  /**
   * After a reconnect into a running match: the start message again and where the start stands, then a full view: the
   * start's at once while the clock waits, else at the next boundary. While the others still load, the new page is
   * waited for again.
   */
  resume(s: Session): void {
    const seat = this.seatOf(s);
    if (!this.match || !this.loading || seat === null) return;
    s.encoder.reset();
    s.send({ t: "start", match: this.matchStart(seat) });
    this.match.showStart(seat);
    if (this.loading.status().phase === "loading") this.loading.reload(seat);
    else s.send({ t: "loading", loading: this.loading.status() });
  }

  private ended(m: LiveMatch): void {
    if (this.match !== m) return;
    this.match = null;
    this.loading?.stop();
    this.loading = null;
    // The booking needs to know who sat where and who left, so it runs before that is forgotten.
    if (this.kind === "queue") this.services.onQueueMatchEnd?.(this, m);
    this.owners = [];
    this.matchFigures = [];
    this.matchScripts = [];
    this.seatAccounts = [];
    this.leftSeats = [];
    this.lastOnSeat = [];
    this.lastWinner = m.winnerName;
    const how = m.aborted ? "aborted" : `winner ${m.winnerName}`;
    const where = m.logFile ? `, log ${m.logFile}` : "";
    this.services.log(`room ${this.code}: match ended at tick ${m.world.tick}, ${how}${where}`);
    this.services.onMatchEnd?.(this, m);
    this.broadcast();
  }

  close(): void {
    this.match?.stop();
    for (const m of this.members.slice()) {
      m.room = null;
      m.send({ t: "lobby" });
    }
    this.members.length = 0;
  }
}
