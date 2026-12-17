// Messages between the match server and its clients. JSON over a WebSocket, one message per frame.
// The view and command types are the rules core's own (re-exported in index.ts); this file adds the envelope
// around them: lobby, match start, per-window views, acknowledgements and errors.
import type { BalanceData, Command, MapData, ModeData, PricingData, TeamName, ViewEvent } from "@cyberlane/sim";
import type { AutomationLevelName } from "./account.ts";
import type { Snapshot, SnapshotDelta } from "./snapshot.ts";

/** Bumped whenever a message changes shape. The server refuses a hello with another version. */
export const PROTOCOL_VERSION = 9;

/** Largest client message the server reads, in bytes. Longer frames are refused without being parsed. */
export const MAX_CLIENT_MESSAGE_BYTES = 4096;
/**
 * Largest client message that carries a whole build (the `quote` and `commit` commands): up to 24 Programs of up to
 * 120 blocks. Every other message keeps the small limit above.
 */
export const MAX_BUILD_MESSAGE_BYTES = 48 * 1024;
export const MAX_NAME_LENGTH = 16;
/** Room codes: four letters from an alphabet without look-alikes. */
export const ROOM_CODE_ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ";
export const ROOM_CODE_LENGTH = 4;

/**
 * Who plays the free seats: "default" = the mode's default bots (Augments only, M1), "programs" = bots that play
 * the Program builds of packages/botclient/src/builds.ts (M3).
 */
export const BOT_STYLES = ["default", "programs"] as const;
export type BotStyle = (typeof BOT_STYLES)[number];

/**
 * The ten standard Operatives (docs/characters/README.md), by the stable id of art/models/operatives/<id>. Every
 * seat plays one of them; they differ in looks, voice and lines only, so the rules core never sees this field.
 * The order is the rotation free seats take them in. The client's tests check this list against
 * art/models/operatives/operatives_table.json.
 */
export const FIGURES = ["lux", "hush", "magpie", "halo", "afk", "oma", "opal", "volty", "mvp", "sudo"] as const;
export type FigureId = (typeof FIGURES)[number];

export function isFigure(v: unknown): v is FigureId {
  return typeof v === "string" && (FIGURES as readonly string[]).includes(v);
}

/**
 * The four automation levels (spec v3, section 5), from "human" (no script) to "full" (everything). A room has
 * one: a queue room the level of its mode, a free room the level its host set. The official client loads only
 * script packages whose manifest stays within it. The server cannot tell a hand from a script, so against a
 * modified client only "full" holds; the lower levels are an agreement the official client keeps.
 */
export const ROOM_AUTOMATION_LEVELS: readonly AutomationLevelName[] = ["human", "base", "noMovement", "full"];

export function isAutomationLevel(v: unknown): v is AutomationLevelName {
  return typeof v === "string" && (ROOM_AUTOMATION_LEVELS as readonly string[]).includes(v);
}

/** The level a mode stands for (`automation` in content/modes.json): "human", "base", "noMovement", else "full". */
export function automationOfMode(automation: string | undefined): AutomationLevelName {
  return automation === "human" || automation === "base" || automation === "noMovement" ? automation : "full";
}

/** True if a package that asks for `level` may run in a room of level `room`. */
export function automationWithin(level: AutomationLevelName, room: AutomationLevelName): boolean {
  return level !== "human" && ROOM_AUTOMATION_LEVELS.indexOf(level) <= ROOM_AUTOMATION_LEVELS.indexOf(room);
}

/**
 * What a client says about the script package it will run: name, level and hash of the locked package. It is the
 * client's own statement and proves nothing (a modified client can say anything and run anything); rooms show it
 * labelled as such.
 */
export interface ScriptClaim {
  /** Package name from the manifest: lower-case letters, digits and dashes. */
  name: string;
  level: Exclude<AutomationLevelName, "human">;
  /** SHA-256 of the locked package, 64 hex digits. */
  hash: string;
}

export const SCRIPT_NAME_PATTERN = /^[a-z0-9][a-z0-9-]{0,39}$/;
export const SCRIPT_HASH_PATTERN = /^[0-9a-f]{64}$/;

// ---------------------------------------------------------------------------------------------------------------
// Client to server

/** Party codes: six letters from the room alphabet (a party is an invited group that queues together). */
export const PARTY_CODE_LENGTH = 6;

export type ClientMessage =
  /**
   * First message on every connection. With `token` the server resumes an earlier session (reconnect). With
   * `ticket` (a one-time room ticket from POST /api/ticket, see account.ts) the connection belongs to an account:
   * the server then uses the account's name and ignores `name`. Without a ticket the player is a guest.
   */
  | { t: "hello"; v: number; name: string; token?: string; ticket?: string }
  /** Account only: enter the queue of a mode, alone or (as the leader) with the own party. */
  | { t: "queue"; mode: string }
  | { t: "unqueue" }
  /** Account only: open a party, join one by its code, or leave it. */
  | { t: "party"; op: "create" | "leave" }
  | { t: "party"; op: "join"; code: string }
  /**
   * Creates a room and joins it as its host. `bots` picks who plays the free seats (default "default"),
   * `automation` the room's automation level (default: the level of the mode).
   */
  | { t: "create"; mode: string; map: string; bots?: BotStyle; automation?: AutomationLevelName }
  | { t: "join"; code: string }
  /**
   * Host only, before the match: change mode, map and, if given, the bot style and the automation level. A change
   * of mode without a level sets the level of the new mode.
   */
  | { t: "config"; mode: string; map: string; bots?: BotStyle; automation?: AutomationLevelName }
  /** Before the match: take a free seat, or `null` to stand up. */
  | { t: "seat"; seat: number | null }
  /** Before the match: the Operative this player plays (one of FIGURES); it follows the player from seat to seat. */
  | { t: "figure"; figure: FigureId }
  /**
   * Before the match: the script package this player will run, or null for none. Kept with the player like the
   * figure; a claim above the room's level is refused (`scriptLevel`) and not shown.
   */
  | { t: "script"; script: ScriptClaim | null }
  /** Host only: start the match; free seats are filled with bots. */
  | { t: "start" }
  | { t: "leave" }
  /** While the match loads: how far this client is, 0 to 1 (shown to the other players). */
  | { t: "loading"; progress: number }
  /** This client has loaded and drawn the match: its clock may start. */
  | { t: "ready" }
  /** A command for the own seat. `n` is the client's own counter, echoed in the acknowledgement. */
  | { t: "cmd"; n: number; cmd: Command }
  | { t: "ping"; c: number };

export type ClientMessageType = ClientMessage["t"];

// ---------------------------------------------------------------------------------------------------------------
// Server to client

export interface ModeInfo {
  id: string;
  maps: string[];
  teamSize: number;
  windowTicks: number;
  automation: string;
}

export interface SeatInfo {
  seat: number;
  team: TeamName;
  /** Index within the team. */
  slot: number;
  /**
   * The human on this seat, or null (a bot plays it). `account` is true if the server knows the player by a
   * passkey account (the name is then the account's name); a guest's name is only what the guest typed. `tier` is
   * the account's rough tier in a ranked room, absent elsewhere. `script` is what the player's client said it
   * will run (unproven, see ScriptClaim); absent: no script announced.
   */
  human: { name: string; connected: boolean; account?: boolean; tier?: string; script?: ScriptClaim } | null;
  /** Bot that takes the seat if no human does. */
  bot: string;
  lane: string;
  /** The Operative on this seat: the human's choice, else the next one of the rotation (see FIGURES). */
  figure: FigureId;
}

export interface RoomInfo {
  code: string;
  mode: string;
  map: string;
  state: "lobby" | "running";
  hostName: string;
  /** True if the receiving client is the host. */
  isHost: boolean;
  /** Seat of the receiving client, or null. */
  you: number | null;
  seats: SeatInfo[];
  /** Members of the room without a seat (they wait in the lobby). */
  watching: string[];
  /** Result of the last match in this room, if any. */
  lastWinner: TeamName | "draw" | null;
  /** Who plays the free seats. */
  bots: BotStyle;
  /**
   * "custom": a room for free play, opened by a player, never rated. "queue": made by the matchmaker; its seats
   * are fixed, nobody is host, and its result is booked. Absent means "custom".
   */
  kind?: "custom" | "queue";
  /** True in a queue room of a ranked mode (automation level "full"). */
  ranked?: boolean;
  /** The room's automation level: what scripts may do here. Queue rooms: the mode's; free rooms: the host's choice. */
  automation: AutomationLevelName;
}

/** An invited group. Its leader queues for everybody; the matchmaker keeps the group on one team. */
export interface PartyInfo {
  code: string;
  members: { name: string; leader: boolean }[];
  /** True if the receiving client leads the party. */
  isLeader: boolean;
}

/** What a waiting client is told about its search. */
export interface QueueStatus {
  mode: string;
  /** Seconds waited so far. */
  waited: number;
  /** Players waiting in this queue, the receiver included. */
  waiting: number;
  /** Seconds after which free seats are given to bots. */
  botsAfter: number;
}

/** Sent to an account after a match of the queue was booked. */
export interface MatchResult {
  mode: string;
  ranked: boolean;
  /** "aborted": the match did not run to its end; ratings stay as they are, except for a player who left. */
  outcome: "win" | "loss" | "draw" | "aborted";
  /** True if the receiver left before the end and was rated as a loser for it. */
  left: boolean;
  /** The rough tier before and after, for ranked modes; null otherwise. */
  tierBefore: string | null;
  tierAfter: string | null;
}

export interface RosterEntry {
  seat: number;
  team: TeamName;
  name: string;
  /** Bot type for bot seats, null for humans. */
  bot: string | null;
  /** The Operative this seat plays (looks, voice and lines only). */
  figure: FigureId;
  /** What the seat's client said it runs, fixed at the start (unproven, see ScriptClaim); absent: nothing announced. */
  script?: ScriptClaim;
}

/** Everything a player knows before the first view: the published content in effect and the roster. */
export interface MatchStart {
  modeId: string;
  mapId: string;
  seat: number;
  team: TeamName;
  tickRate: number;
  windowTicks: number;
  map: MapData;
  /** Balance in effect for this match (balance.json with the mode's overrides applied). */
  balance: BalanceData;
  mode: ModeData;
  roster: RosterEntry[];
  /**
   * The price function's coefficients in effect (content/pricing.json as the server loaded it). With them and
   * `balance` a client computes the same P(E) as the server for previews; the binding figure is a `quote`.
   */
  pricing: PricingData;
  /** The automation level of this match (the room's level when it started). */
  automation: AutomationLevelName;
}

/**
 * The match before its clock runs. After `start` every human loads the match; the clock starts when all of them said
 * `ready`, after a short countdown. A player whose loading makes no progress for a while, or takes too long altogether,
 * is no longer waited for and joins when done. Sent after `start`, on every change until the clock runs, and once more
 * when it runs.
 */
export interface MatchLoading {
  /** "loading": waiting for players; "countdown": the clock starts in `ms`; "running": it runs (a player joins late). */
  phase: "loading" | "countdown" | "running";
  /** Loading: milliseconds until the match starts at the latest, without the players still loading (it moves on while
   * they make progress). Countdown: until the clock starts. */
  ms: number;
  /** By seat: how far its player has loaded, 0 to 1; 1 for a bot and for a player who is ready. */
  progress: number[];
  /** By seat: the player said `ready` (bots are ready at once). */
  ready: boolean[];
}

export type ErrorCode =
  | "badJson"
  | "badMessage"
  | "tooLarge"
  | "binary"
  | "version"
  | "helloFirst"
  | "unknownMode"
  | "unknownMap"
  | "unknownRoom"
  | "roomFull"
  | "serverFull"
  | "notInRoom"
  | "notHost"
  | "notInLobby"
  | "badSeat"
  | "seatTaken"
  | "noHumans"
  | "notRunning"
  | "notSeated"
  | "badCommand"
  | "rateLimited"
  | "matchOver"
  /** The ticket in a hello was unknown, used or expired. */
  | "badTicket"
  /** Queues and parties need an account; this server has none, or the connection is a guest's or signed out. */
  | "accountRequired"
  | "inRoom"
  | "inQueue"
  | "notQueued"
  | "queueRoom"
  | "unknownParty"
  | "partyFull"
  | "notLeader"
  | "partyTooLarge"
  | "partyNotReady"
  /** A script claim asks for more than the room's automation level permits. */
  | "scriptLevel"
  | "internal";

export interface ViewMessage {
  t: "view";
  /** True: `s` is a full snapshot. False: `s` is a delta against the previous view message on this connection. */
  key: boolean;
  s: Snapshot | SnapshotDelta;
  /** What the player perceived during the window that just ended; never delta-encoded. */
  e: ViewEvent[];
}

export type ServerMessage =
  /** `account` is true if the connection proved an account with its ticket; `name` is then the account's name. */
  | { t: "welcome"; v: number; token: string; name: string; modes: ModeInfo[]; account?: boolean }
  | { t: "room"; room: RoomInfo }
  /** The client's party, or null (none, left, dissolved). */
  | { t: "party"; party: PartyInfo | null }
  /** The client's search, or null (not searching: never started, cancelled, or a match was found). */
  | { t: "queue"; queue: QueueStatus | null }
  | { t: "result"; result: MatchResult }
  /** The client is in no room (after leave, or when its room closed). */
  | { t: "lobby" }
  | { t: "start"; match: MatchStart }
  | { t: "loading"; loading: MatchLoading }
  | ViewMessage
  /**
   * Command `n` was accepted into window `w`; it takes effect at tick (w + 1) * windowTicks. `q` is its sequence
   * number in the rules core, which is what a later `rejected` event names.
   */
  | { t: "ack"; n: number; w: number; q: number }
  | { t: "error"; code: ErrorCode; n?: number; detail?: string }
  | { t: "pong"; c: number; tick: number };

export type ServerMessageType = ServerMessage["t"];
