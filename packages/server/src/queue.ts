// Queues and parties. One queue per mode (a mode fixes team size and automation level). The decisions are made by
// the pure matchmaker of @cyberlane/accounts; this file keeps who is waiting, builds the rooms it proposes, and books
// the results of the matches played in them. Only matches made here are ever rated: the server seated the players,
// ran the match and saw the Core fall, so nothing in a booking comes from a client.
import { randomInt, randomUUID } from "node:crypto";
import type { AccountService, BotCandidate, Level, MatchReport, ProposedMatch, QueueTicket } from "@cyberlane/accounts";
import { botAccountId, findMatches, isRanked, levelOfMode } from "@cyberlane/accounts";
import type { ErrorCode, MatchResult, PartyInfo, QueueInfo, QueueStatus } from "@cyberlane/protocol";
import { PARTY_CODE_LENGTH, ROOM_CODE_ALPHABET } from "@cyberlane/protocol";
import type { ContentCatalog } from "./catalog.ts";
import type { LiveMatch } from "./match.ts";
import type { Room } from "./room.ts";
import { PROGRAM_BOT_ROTATION } from "./room.ts";
import type { Session } from "./session.ts";

export interface QueueOptions {
  /** How often the matchmaker looks at the queues, in milliseconds. */
  tickMs: number;
  /** Modes that have a queue; null: every mode of the content. */
  modes: string[] | null;
  /** Enable rated queues after every buyable block passes the balance hunt. */
  rated: boolean;
  /** Bots may fill free seats. Without them a match starts only when every seat has a person. */
  bots: boolean;
  /** A waiting client is told how its search stands this often, in matchmaker ticks. */
  statusEveryTicks: number;
  maxPartySize: number;
}

export const DEFAULT_QUEUE: QueueOptions = {
  tickMs: 1000,
  modes: null,
  rated: false,
  bots: true,
  statusEveryTicks: 5,
  maxPartySize: 8,
};

interface Party {
  code: string;
  leader: Session;
  members: Session[];
}

interface Ticket {
  id: string;
  mode: string;
  sessions: Session[];
  ratings: { mu: number; sigma: number }[];
  since: number;
}

/** What is remembered about a match made here until it is booked. */
interface QueueRoomState {
  matchId: string;
  mode: string;
  level: Level;
  map: string;
  ranked: boolean;
  /**
   * Per seat: the account that plays it (a player's, or a bot type's rating identity) and the rating it was matched
   * with. The rating is kept so that the match can still be booked for the others if this account is deleted
   * before the match ends.
   */
  seats: { accountId: string; isBot: boolean; rating: { mu: number; sigma: number } }[];
  /** The room has reported the end of its match (once). */
  reported: boolean;
  /** The match is in the database. Set only after the write succeeded. */
  booked: boolean;
}

/** How often a booking that failed in the database is tried before it is given up. */
const MAX_BOOKING_ATTEMPTS = 5;

export interface QueueDeps {
  service: AccountService;
  catalog: ContentCatalog;
  /** Makes a room the server tracks, or null if the server has no room left. */
  createRoom(modeId: string, mapId: string): Room | null;
  /** The live session of an account, if it is connected to this server. */
  sessionOfAccount(accountId: string): Session | null;
  log(line: string): void;
  now(): number;
}

export class QueueManager {
  private readonly parties = new Map<string, Party>();
  private readonly partyOf = new Map<Session, Party>();
  private readonly tickets = new Map<string, Ticket>();
  private readonly ticketOf = new Map<Session, Ticket>();
  private readonly rooms = new Map<Room, QueueRoomState>();
  private readonly roomOfAccount = new Map<string, Room>();
  private unbooked: { state: QueueRoomState; report: MatchReport; notify: (Session | null)[]; attempt: number }[] = [];
  private readonly deps: QueueDeps;
  private readonly options: QueueOptions;
  private timer: ReturnType<typeof setInterval> | null = null;
  private ticks = 0;
  private nextTicket = 1;

  constructor(deps: QueueDeps, options: Partial<QueueOptions> = {}) {
    this.deps = deps;
    this.options = { ...DEFAULT_QUEUE, ...options };
  }

  start(): void {
    if (this.timer) return;
    this.timer = setInterval(() => {
      try {
        this.tick();
      } catch (err) {
        this.deps.log(`matchmaker: a tick failed: ${err instanceof Error ? (err.stack ?? err.message) : String(err)}`);
      }
    }, this.options.tickMs);
    this.timer.unref();
  }

  stop(): void {
    if (this.timer) clearInterval(this.timer);
    this.timer = null;
  }

  // -------------------------------------------------------------------------------------------------------------
  // What exists

  private queueable(modeId: string): boolean {
    const mode = this.deps.catalog.mode(modeId);
    return mode !== undefined
      && (this.options.rated || !isRanked(levelOfMode(mode.automation)))
      && (this.options.modes === null || this.options.modes.includes(modeId));
  }

  queueInfos(): QueueInfo[] {
    return this.deps.catalog
      .modeInfos()
      .filter((m) => this.queueable(m.id))
      .map((m) => {
        const level = levelOfMode(m.automation);
        return { mode: m.id, level, teamSize: m.teamSize, ranked: isRanked(level) };
      });
  }

  isQueued(s: Session): boolean {
    return this.ticketOf.has(s);
  }

  waiting(modeId: string): number {
    let n = 0;
    for (const t of this.tickets.values()) if (t.mode === modeId) n += t.sessions.length;
    return n;
  }

  /** The bot types that may fill seats in a mode: the mode's own default bots and the Program bots. */
  private botTypes(modeId: string): string[] {
    const mode = this.deps.catalog.mode(modeId);
    const types = new Set<string>();
    for (const b of mode?.defaultBots ?? []) types.add(b.type);
    for (const b of PROGRAM_BOT_ROTATION) types.add(b);
    return Array.from(types);
  }

  private botCandidates(modeId: string, level: Level): BotCandidate[] {
    if (!this.options.bots) return [];
    return this.botTypes(modeId).map((type) => {
      const r = this.deps.service.botRating(type, modeId, level);
      return { key: botAccountId(type), rating: { mu: r.mu, sigma: r.sigma } };
    });
  }

  // -------------------------------------------------------------------------------------------------------------
  // Parties

  private usable(s: Session): boolean {
    // Asked whenever it matters (entering a queue, a party, and at every look at the queues): the account session
    // is alive and the account still exists. A session that ended or an account that was deleted since the
    // connection was made cannot queue, and a ticket of such a session is dropped before matches are made.
    return s.account !== null && s.connected && this.deps.service.accountUsable(s.account.sessionRef);
  }

  private partyInfo(p: Party, viewer: Session): PartyInfo {
    return { code: p.code, members: p.members.map((m) => ({ name: m.name, leader: m === p.leader })), isLeader: p.leader === viewer };
  }

  private broadcastParty(p: Party): void {
    for (const m of p.members) m.send({ t: "party", party: this.partyInfo(p, m) });
  }

  private newPartyCode(): string {
    for (;;) {
      let code = "";
      for (let i = 0; i < PARTY_CODE_LENGTH; i++) code += ROOM_CODE_ALPHABET[randomInt(ROOM_CODE_ALPHABET.length)];
      if (!this.parties.has(code)) return code;
    }
  }

  party(s: Session, op: "create" | "join" | "leave", code?: string): ErrorCode | null {
    if (op === "leave") {
      this.leaveParty(s);
      s.send({ t: "party", party: null });
      return null;
    }
    if (!this.usable(s)) return "accountRequired";
    if (this.ticketOf.has(s)) return "inQueue";
    if (op === "create") {
      this.leaveParty(s);
      const p: Party = { code: this.newPartyCode(), leader: s, members: [s] };
      this.parties.set(p.code, p);
      this.partyOf.set(s, p);
      this.broadcastParty(p);
      return null;
    }
    const p = code ? this.parties.get(code) : undefined;
    if (!p) return "unknownParty";
    if (p.members.includes(s)) {
      this.broadcastParty(p);
      return null;
    }
    if (p.members.length >= this.options.maxPartySize) return "partyFull";
    // A party that is already searching was sized for its queue; it does not grow while it waits.
    if (this.ticketOf.has(p.leader)) return "inQueue";
    this.leaveParty(s);
    p.members.push(s);
    this.partyOf.set(s, p);
    this.broadcastParty(p);
    return null;
  }

  private leaveParty(s: Session): void {
    const p = this.partyOf.get(s);
    if (!p) return;
    // A party that is searching stops searching when anybody leaves it.
    const t = this.ticketOf.get(p.leader);
    if (t) this.dropTicket(t);
    this.partyOf.delete(s);
    p.members.splice(p.members.indexOf(s), 1);
    if (p.members.length === 0) {
      this.parties.delete(p.code);
      return;
    }
    if (p.leader === s) p.leader = p.members[0];
    this.broadcastParty(p);
  }

  // -------------------------------------------------------------------------------------------------------------
  // Queue

  private status(t: Ticket, now: number): QueueStatus {
    return {
      mode: t.mode,
      waited: Math.floor((now - t.since) / 1000),
      waiting: this.waiting(t.mode),
      botsAfter: this.options.bots ? Math.ceil(this.deps.service.cfg.matchmaking.botFillAfterMs / 1000) : -1,
    };
  }

  private dropTicket(t: Ticket): void {
    this.tickets.delete(t.id);
    for (const s of t.sessions) {
      this.ticketOf.delete(s);
      s.send({ t: "queue", queue: null });
    }
  }

  enqueue(s: Session, modeId: string): ErrorCode | null {
    if (!this.usable(s)) return "accountRequired";
    if (!this.queueable(modeId)) return "unknownMode";
    const mode = this.deps.catalog.mode(modeId);
    if (!mode) return "unknownMode";
    const party = this.partyOf.get(s);
    if (party && party.leader !== s) return "notLeader";
    const sessions = party ? party.members.slice() : [s];
    if (sessions.some((m) => this.ticketOf.has(m))) return "inQueue";
    if (sessions.length > mode.teamSize) return "partyTooLarge";
    if (s.room) return "inRoom";
    if (sessions.some((m) => !this.usable(m) || m.room !== null)) return "partyNotReady";
    const level = levelOfMode(mode.automation);
    const now = this.deps.now();
    const t: Ticket = {
      id: `q${this.nextTicket++}`,
      mode: modeId,
      sessions,
      // The rating is read from the database for the account the server knows the session by.
      ratings: sessions.map((m) => {
        const r = this.deps.service.ratingOf((m.account as { id: string }).id, modeId, level);
        return { mu: r.mu, sigma: r.sigma };
      }),
      since: now,
    };
    this.tickets.set(t.id, t);
    for (const m of sessions) this.ticketOf.set(m, t);
    const status = this.status(t, now);
    for (const m of sessions) m.send({ t: "queue", queue: status });
    return null;
  }

  dequeue(s: Session): ErrorCode | null {
    const t = this.ticketOf.get(s);
    if (!t) return "notQueued";
    this.dropTicket(t);
    return null;
  }

  /** The session's connection closed, or the session ended: it stops searching and leaves its party. */
  sessionGone(s: Session): void {
    const t = this.ticketOf.get(s);
    if (t) this.dropTicket(t);
    this.leaveParty(s);
  }

  /** One look at every queue. Starts the matches the matchmaker proposes. */
  tick(): void {
    this.ticks++;
    // Bookings that failed in the database are tried again first.
    for (const b of this.unbooked.splice(0)) this.book(b.state, b.report, b.notify, b.attempt);
    const now = this.deps.now();
    const cfg = this.deps.service.cfg;
    const modes = new Set<string>();
    for (const t of this.tickets.values()) {
      // Whoever lost the connection or the account session since queueing is taken out before matches are made.
      if (t.sessions.some((s) => !this.usable(s) || s.room !== null)) this.dropTicket(t);
      else modes.add(t.mode);
    }
    for (const modeId of modes) {
      const mode = this.deps.catalog.mode(modeId);
      if (!mode) continue;
      const level = levelOfMode(mode.automation);
      const tickets: QueueTicket[] = [];
      for (const t of this.tickets.values()) {
        if (t.mode !== modeId) continue;
        tickets.push({ id: t.id, since: t.since, members: t.sessions.map((s, i) => ({ key: (s.account as { id: string }).id, rating: t.ratings[i] })) });
      }
      const proposals = findMatches(tickets, mode.teamSize, this.botCandidates(modeId, level), now, cfg.matchmaking, cfg.rating);
      for (const p of proposals) this.startMatch(modeId, level, mode.maps, p);
    }
    if (this.ticks % this.options.statusEveryTicks === 0) {
      for (const t of this.tickets.values()) {
        const status = this.status(t, now);
        for (const s of t.sessions) s.send({ t: "queue", queue: status });
      }
    }
  }

  private startMatch(modeId: string, level: Level, maps: string[], p: ProposedMatch): void {
    const service = this.deps.service;
    const mapId = maps[randomInt(maps.length)];
    const tickets = p.tickets.map((id) => this.tickets.get(id)).filter((t): t is Ticket => t !== undefined);
    if (tickets.length !== p.tickets.length) return;
    const sessionOf = new Map<string, Session>();
    for (const t of tickets) for (const s of t.sessions) sessionOf.set((s.account as { id: string }).id, s);
    const room = this.deps.createRoom(modeId, mapId);
    if (!room) return; // no room left on the server: everybody keeps waiting
    room.kind = "queue";
    room.ranked = isRanked(level);
    room.fixedBots = [];
    const state: QueueRoomState = { matchId: randomUUID(), mode: modeId, level, map: mapId, ranked: room.ranked, seats: [], reported: false, booked: false };
    const teamSize = p.teams[0].length;
    for (let team = 0; team < 2; team++) {
      p.teams[team].forEach((seat, slot) => {
        const index = team * teamSize + slot;
        if (seat.kind === "bot") {
          room.fixedBots![index] = seat.key.slice("bot:".length);
          room.seatTiers[index] = null;
          state.seats[index] = { accountId: seat.key, isBot: true, rating: { mu: seat.rating.mu, sigma: seat.rating.sigma } };
          return;
        }
        const s = sessionOf.get(seat.key) as Session;
        room.fixedBots![index] = null;
        const r = service.ratingOf(seat.key, modeId, level);
        room.seatTiers[index] = service.tier(r, r.matches, level);
        state.seats[index] = { accountId: seat.key, isBot: false, rating: { mu: r.mu, sigma: r.sigma } };
        room.place(s, index);
        this.roomOfAccount.set(seat.key, room);
      });
    }
    for (const t of tickets) this.dropTicket(t);
    this.rooms.set(room, state);
    const people = state.seats.filter((x) => !x.isBot).length;
    this.deps.log(`matchmaker: ${modeId} on ${mapId}, room ${room.code}, ${people} player(s), ${state.seats.length - people} bot(s), waited ${Math.round(p.waitedMs / 1000)} s, win chance A ${(p.winChanceA * 100).toFixed(0)} %`);
    room.begin();
  }

  /** The queue room an account is playing in, so that a new connection of the account finds its seat again. */
  runningRoomOf(accountId: string): Room | null {
    const room = this.roomOfAccount.get(accountId);
    return room && room.match ? room : null;
  }

  /** May this session enter this room by its code? Queue rooms admit only the players the matchmaker put there. */
  mayJoin(room: Room, s: Session): boolean {
    if (room.kind !== "queue") return true;
    const state = this.rooms.get(room);
    return state !== undefined && s.account !== null && state.seats.some((x) => !x.isBot && x.accountId === s.account?.id);
  }

  /**
   * A match made here ended (or was aborted): book it. Called by the room while it still knows who sat where and
   * who left. The booking is one transaction keyed by the match id, so it cannot be applied twice.
   */
  matchEnded(room: Room, match: LiveMatch): void {
    const state = this.rooms.get(room);
    if (!state || state.reported) return;
    state.reported = true;
    const tickRate = match.ctx.rules.tickRate || 30;
    const teamSize = state.seats.length / 2;
    const report: MatchReport = {
      id: state.matchId,
      mode: state.mode,
      level: state.level,
      map: state.map,
      ranked: state.ranked,
      outcome: match.aborted || match.winnerName === null ? "aborted" : "finished",
      winner: match.aborted ? null : match.winnerName,
      endedAt: this.deps.now(),
      durationSeconds: match.world.tick / tickRate,
      seats: state.seats.map((x, seat) => ({ seat, team: seat < teamSize ? ("A" as const) : ("B" as const), accountId: x.accountId, isBot: x.isBot, left: !x.isBot && room.leftSeats[seat] === true, rating: x.rating })),
    };
    for (const x of state.seats) if (!x.isBot && this.roomOfAccount.get(x.accountId) === room) this.roomOfAccount.delete(x.accountId);
    // Who is told: the session on the seat (it may have become a guest's if its account session ran out during the
    // match), or for a player who left the room, the live connection of the account.
    // Failing both, the connection that held the seat last, unless it has become another account's since.
    const notify = state.seats.map((x, seat) => {
      if (x.isBot) return null;
      const last = room.lastOnSeat[seat] ?? null;
      const lastOk = last !== null && (last.account === null || last.account.id === x.accountId) ? last : null;
      return room.seats[seat] ?? this.deps.sessionOfAccount(x.accountId) ?? lastOk;
    });
    this.book(state, report, notify, 1);
  }

  /**
   * Writes a match to the database and tells its players. A match counts as booked only when the write succeeded.
   * A participant who was deleted meanwhile is no reason for a failure (the store books around it). If the write
   * fails for another reason (the disk, a lock), the report is kept and tried again with the next ticks of the
   * matchmaker, a few times, before it is given up with a line in the log.
   */
  private book(state: QueueRoomState, report: MatchReport, notify: (Session | null)[], attempt: number): void {
    let changes;
    try {
      changes = this.deps.service.recordMatch(report);
    } catch (err) {
      const why = err instanceof Error ? err.message : String(err);
      if (attempt >= MAX_BOOKING_ATTEMPTS) {
        this.deps.log(`matchmaker: booking a match failed ${attempt} times and is given up, ratings unchanged: ${why}`);
        return;
      }
      this.deps.log(`matchmaker: booking a match failed (attempt ${attempt}), it will be tried again: ${why}`);
      this.unbooked.push({ state, report, notify, attempt: attempt + 1 });
      return;
    }
    state.booked = true;
    if (!changes) return;
    state.seats.forEach((x, seat) => {
      if (x.isBot) return;
      const c = changes.get(x.accountId);
      const s = notify[seat];
      if (!c || !s) return;
      const result: MatchResult = { mode: state.mode, ranked: state.ranked, outcome: c.result === "none" ? "aborted" : c.result, left: c.left, tierBefore: c.tierBefore, tierAfter: c.tierAfter };
      s.send({ t: "result", result });
    });
  }

  /** Bookings that failed and wait for another try. */
  pendingBookings(): number {
    return this.unbooked.length;
  }

  roomClosed(room: Room): void {
    const state = this.rooms.get(room);
    if (!state) return;
    for (const x of state.seats) if (!x.isBot && this.roomOfAccount.get(x.accountId) === room) this.roomOfAccount.delete(x.accountId);
    this.rooms.delete(room);
  }
}
