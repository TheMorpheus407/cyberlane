// Messages between the match server and its clients. JSON over a WebSocket, one message per frame.
// The view and command types are the rules core's own (re-exported in index.ts); this file adds the envelope
// around them: lobby, match start, per-window views, acknowledgements and errors.
#pragma once

#include <string>

#include "base/base.h"
#include "protocol/account.h"
#include "sim/content/data.h"
#include "sim/systems/commands.h"
#include "sim/systems/events.h"

namespace cl::protocol {

/** Bumped whenever a message changes shape. The server refuses a hello with another version. */
inline constexpr double PROTOCOL_VERSION = 9;

/** Largest client message the server reads, in bytes. Longer frames are refused without being parsed. */
inline constexpr double MAX_CLIENT_MESSAGE_BYTES = 4096;
/**
 * Largest client message that carries a whole build (the `quote` and `commit` commands): up to 24 Programs of up to
 * 120 blocks. Every other message keeps the small limit above.
 */
inline constexpr double MAX_BUILD_MESSAGE_BYTES = 48 * 1024;
inline constexpr double MAX_NAME_LENGTH = 16;
/** Room codes: four letters from an alphabet without look-alikes. */
inline const std::string ROOM_CODE_ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ";
inline constexpr double ROOM_CODE_LENGTH = 4;

CL_ENUM(BotStyle, default_, programs);

/**
 * Who plays the free seats: "default" = the mode's default bots (Augments only, M1), "programs" = bots that play
 * the Program builds of packages/botclient/src/builds.ts (M3).
 */
base::Array<BotStyle> BOT_STYLES();

CL_ENUM(FigureId, lux, hush, magpie, halo, afk, oma, opal, volty, mvp, sudo);

/**
 * The ten standard Operatives (docs/characters/README.md), by the stable id of art/models/operatives/<id>. Every
 * seat plays one of them; they differ in looks, voice and lines only, so the rules core never sees this field.
 * The order is the rotation free seats take them in. The client's tests check this list against
 * art/models/operatives/operatives_table.json.
 */
base::Array<FigureId> FIGURES();

bool isFigure(base::Json v);

/**
 * The four automation levels (spec v3, section 5), from "human" (no script) to "full" (everything). A room has
 * one: a queue room the level of its mode, a free room the level its host set. The official client loads only
 * script packages whose manifest stays within it. The server cannot tell a hand from a script, so against a
 * modified client only "full" holds; the lower levels are an agreement the official client keeps.
 */
base::Array<AutomationLevelName> ROOM_AUTOMATION_LEVELS();

bool isAutomationLevel(base::Json v);

/** The level a mode stands for (`automation` in content/modes.json): "human", "base", "noMovement", else "full". */
AutomationLevelName automationOfMode(base::Opt<std::string> automation = base::none);

/** True if a package that asks for `level` may run in a room of level `room`. */
bool automationWithin(AutomationLevelName level, AutomationLevelName room);

CL_ENUM(ScriptClaimLevel, base_, noMovement, full);

/**
 * What a client says about the script package it will run: name, level and hash of the locked package. It is the
 * client's own statement and proves nothing (a modified client can say anything and run anything); rooms show it
 * labelled as such.
 */
struct ScriptClaim {
  /** Package name from the manifest: lower-case letters, digits and dashes. */
  std::string name;
  ScriptClaimLevel level;
  /** SHA-256 of the locked package, 64 hex digits. */
  std::string hash;
};
CL_FIELDS(ScriptClaim, name, level, hash);

base::RegExp SCRIPT_NAME_PATTERN();
base::RegExp SCRIPT_HASH_PATTERN();

// ---------------------------------------------------------------------------------------------------------------
// Client to server

/** Party codes: six letters from the room alphabet (a party is an invited group that queues together). */
inline constexpr double PARTY_CODE_LENGTH = 6;

CL_ENUM(ClientMessageTag, hello, queue, unqueue, party, create, join, config, seat, figure, script, start, leave, loading, ready, cmd, ping);

/**
 * First message on every connection. With `token` the server resumes an earlier session (reconnect). With
 * `ticket` (a one-time room ticket from POST /api/ticket, see account.ts) the connection belongs to an account:
 * the server then uses the account's name and ignores `name`. Without a ticket the player is a guest.
 */
struct ClientMessageHello {
  ClientMessageTag t = ClientMessageTag::hello;
  double v;
  std::string name;
  base::Opt<std::string> token = base::none;
  base::Opt<std::string> ticket = base::none;
};
CL_FIELDS(ClientMessageHello, t, v, name, token, ticket);
CL_TAG(ClientMessageHello, t);

/** Account only: enter the queue of a mode, alone or (as the leader) with the own party. */
struct ClientMessageQueue {
  ClientMessageTag t = ClientMessageTag::queue;
  std::string mode;
};
CL_FIELDS(ClientMessageQueue, t, mode);
CL_TAG(ClientMessageQueue, t);

struct ClientMessageUnqueue {
  ClientMessageTag t = ClientMessageTag::unqueue;
};
CL_FIELDS(ClientMessageUnqueue, t);
CL_TAG(ClientMessageUnqueue, t);

CL_ENUM(ClientMessagePartyOp, create, leave);
/** Account only: open a party, join one by its code, or leave it. */
struct ClientMessageParty {
  ClientMessageTag t = ClientMessageTag::party;
  ClientMessagePartyOp op;
};
CL_FIELDS(ClientMessageParty, t, op);
CL_TAG(ClientMessageParty, t);

CL_ENUM(ClientMessagePartyJoinOp, join);
struct ClientMessagePartyJoin {
  ClientMessageTag t = ClientMessageTag::party;
  ClientMessagePartyJoinOp op = ClientMessagePartyJoinOp::join;
  std::string code;
};
CL_FIELDS(ClientMessagePartyJoin, t, op, code);
CL_TAG(ClientMessagePartyJoin, op);

/**
 * Creates a room and joins it as its host. `bots` picks who plays the free seats (default "default"),
 * `automation` the room's automation level (default: the level of the mode).
 */
struct ClientMessageCreate {
  ClientMessageTag t = ClientMessageTag::create;
  std::string mode;
  std::string map;
  base::Opt<BotStyle> bots = base::none;
  base::Opt<AutomationLevelName> automation = base::none;
};
CL_FIELDS(ClientMessageCreate, t, mode, map, bots, automation);
CL_TAG(ClientMessageCreate, t);

struct ClientMessageJoin {
  ClientMessageTag t = ClientMessageTag::join;
  std::string code;
};
CL_FIELDS(ClientMessageJoin, t, code);
CL_TAG(ClientMessageJoin, t);

/**
 * Host only, before the match: change mode, map and, if given, the bot style and the automation level. A change
 * of mode without a level sets the level of the new mode.
 */
struct ClientMessageConfig {
  ClientMessageTag t = ClientMessageTag::config;
  std::string mode;
  std::string map;
  base::Opt<BotStyle> bots = base::none;
  base::Opt<AutomationLevelName> automation = base::none;
};
CL_FIELDS(ClientMessageConfig, t, mode, map, bots, automation);
CL_TAG(ClientMessageConfig, t);

/** Before the match: take a free seat, or `null` to stand up. */
struct ClientMessageSeat {
  ClientMessageTag t = ClientMessageTag::seat;
  base::Null<double> seat;
};
CL_FIELDS(ClientMessageSeat, t, seat);
CL_TAG(ClientMessageSeat, t);

/** Before the match: the Operative this player plays (one of FIGURES); it follows the player from seat to seat. */
struct ClientMessageFigure {
  ClientMessageTag t = ClientMessageTag::figure;
  FigureId figure;
};
CL_FIELDS(ClientMessageFigure, t, figure);
CL_TAG(ClientMessageFigure, t);

/**
 * Before the match: the script package this player will run, or null for none. Kept with the player like the
 * figure; a claim above the room's level is refused (`scriptLevel`) and not shown.
 */
struct ClientMessageScript {
  ClientMessageTag t = ClientMessageTag::script;
  base::Null<base::Ref<ScriptClaim>> script;
};
CL_FIELDS(ClientMessageScript, t, script);
CL_TAG(ClientMessageScript, t);

/** Host only: start the match; free seats are filled with bots. */
struct ClientMessageStart {
  ClientMessageTag t = ClientMessageTag::start;
};
CL_FIELDS(ClientMessageStart, t);
CL_TAG(ClientMessageStart, t);

struct ClientMessageLeave {
  ClientMessageTag t = ClientMessageTag::leave;
};
CL_FIELDS(ClientMessageLeave, t);
CL_TAG(ClientMessageLeave, t);

/** While the match loads: how far this client is, 0 to 1 (shown to the other players). */
struct ClientMessageLoading {
  ClientMessageTag t = ClientMessageTag::loading;
  double progress;
};
CL_FIELDS(ClientMessageLoading, t, progress);
CL_TAG(ClientMessageLoading, t);

/** This client has loaded and drawn the match: its clock may start. */
struct ClientMessageReady {
  ClientMessageTag t = ClientMessageTag::ready;
};
CL_FIELDS(ClientMessageReady, t);
CL_TAG(ClientMessageReady, t);

/** A command for the own seat. `n` is the client's own counter, echoed in the acknowledgement. */
struct ClientMessageCmd {
  ClientMessageTag t = ClientMessageTag::cmd;
  double n;
  sim::Command cmd;
};
CL_FIELDS(ClientMessageCmd, t, n, cmd);
CL_TAG(ClientMessageCmd, t);

struct ClientMessagePing {
  ClientMessageTag t = ClientMessageTag::ping;
  double c;
};
CL_FIELDS(ClientMessagePing, t, c);
CL_TAG(ClientMessagePing, t);

using ClientMessage =
    base::Union<ClientMessageHello, ClientMessageQueue, ClientMessageUnqueue, ClientMessagePartyJoin, ClientMessageParty, ClientMessageCreate,
                ClientMessageJoin, ClientMessageConfig, ClientMessageSeat, ClientMessageFigure, ClientMessageScript, ClientMessageStart,
                ClientMessageLeave, ClientMessageLoading, ClientMessageReady, ClientMessageCmd, ClientMessagePing>;

using ClientMessageType = ClientMessageTag;

// ---------------------------------------------------------------------------------------------------------------
// Server to client

struct ModeInfo {
  std::string id;
  base::Array<std::string> maps;
  double teamSize;
  double windowTicks;
  std::string automation;
};
CL_FIELDS(ModeInfo, id, maps, teamSize, windowTicks, automation);

struct SeatInfoHuman {
  std::string name;
  bool connected;
  base::Opt<bool> account = base::none;
  base::Opt<std::string> tier = base::none;
  base::Opt<base::Ref<ScriptClaim>> script = base::none;
};
CL_FIELDS(SeatInfoHuman, name, connected, account, tier, script);
struct SeatInfo {
  double seat;
  sim::TeamName team;
  /** Index within the team. */
  double slot;
  /**
   * The human on this seat, or null (a bot plays it). `account` is true if the server knows the player by a
   * passkey account (the name is then the account's name); a guest's name is only what the guest typed. `tier` is
   * the account's rough tier in a ranked room, absent elsewhere. `script` is what the player's client said it
   * will run (unproven, see ScriptClaim); absent: no script announced.
   */
  base::Null<base::Ref<SeatInfoHuman>> human;
  /** Bot that takes the seat if no human does. */
  std::string bot;
  std::string lane;
  /** The Operative on this seat: the human's choice, else the next one of the rotation (see FIGURES). */
  FigureId figure;
};
CL_FIELDS(SeatInfo, seat, team, slot, human, bot, lane, figure);

CL_ENUM(RoomInfoState, lobby, running);
CL_ENUM(RoomInfoLastWinner, A, B, draw);
CL_ENUM(RoomInfoKind, custom, queue);
struct RoomInfo {
  std::string code;
  std::string mode;
  std::string map;
  RoomInfoState state;
  std::string hostName;
  /** True if the receiving client is the host. */
  bool isHost;
  /** Seat of the receiving client, or null. */
  base::Null<double> you;
  base::Array<base::Ref<SeatInfo>> seats;
  /** Members of the room without a seat (they wait in the lobby). */
  base::Array<std::string> watching;
  /** Result of the last match in this room, if any. */
  base::Null<RoomInfoLastWinner> lastWinner;
  /** Who plays the free seats. */
  BotStyle bots;
  /**
   * "custom": a room for free play, opened by a player, never rated. "queue": made by the matchmaker; its seats
   * are fixed, nobody is host, and its result is booked. Absent means "custom".
   */
  base::Opt<RoomInfoKind> kind = base::none;
  /** True in a queue room of a ranked mode (automation level "full"). */
  base::Opt<bool> ranked = base::none;
  /** The room's automation level: what scripts may do here. Queue rooms: the mode's; free rooms: the host's choice. */
  AutomationLevelName automation;
};
CL_FIELDS(RoomInfo, code, mode, map, state, hostName, isHost, you, seats, watching, lastWinner, bots, kind, ranked, automation);

struct PartyInfoMembers {
  std::string name;
  bool leader;
};
CL_FIELDS(PartyInfoMembers, name, leader);
/** An invited group. Its leader queues for everybody; the matchmaker keeps the group on one team. */
struct PartyInfo {
  std::string code;
  base::Array<base::Ref<PartyInfoMembers>> members;
  /** True if the receiving client leads the party. */
  bool isLeader;
};
CL_FIELDS(PartyInfo, code, members, isLeader);

/** What a waiting client is told about its search. */
struct QueueStatus {
  std::string mode;
  /** Seconds waited so far. */
  double waited;
  /** Players waiting in this queue, the receiver included. */
  double waiting;
  /** Seconds after which free seats are given to bots. */
  double botsAfter;
};
CL_FIELDS(QueueStatus, mode, waited, waiting, botsAfter);

CL_ENUM(MatchResultOutcome, win, loss, draw, aborted);
/** Sent to an account after a match of the queue was booked. */
struct MatchResult {
  std::string mode;
  bool ranked;
  /** "aborted": the match did not run to its end; ratings stay as they are, except for a player who left. */
  MatchResultOutcome outcome;
  /** True if the receiver left before the end and was rated as a loser for it. */
  bool left;
  /** The rough tier before and after, for ranked modes; null otherwise. */
  base::Null<std::string> tierBefore;
  base::Null<std::string> tierAfter;
};
CL_FIELDS(MatchResult, mode, ranked, outcome, left, tierBefore, tierAfter);

struct RosterEntry {
  double seat;
  sim::TeamName team;
  std::string name;
  /** Bot type for bot seats, null for humans. */
  base::Null<std::string> bot;
  /** The Operative this seat plays (looks, voice and lines only). */
  FigureId figure;
  /** What the seat's client said it runs, fixed at the start (unproven, see ScriptClaim); absent: nothing announced. */
  base::Opt<base::Ref<ScriptClaim>> script = base::none;
};
CL_FIELDS(RosterEntry, seat, team, name, bot, figure, script);

/** Everything a player knows before the first view: the published content in effect and the roster. */
struct MatchStart {
  std::string modeId;
  std::string mapId;
  double seat;
  sim::TeamName team;
  double tickRate;
  double windowTicks;
  base::Ref<sim::MapData> map;
  /** Balance in effect for this match (balance.json with the mode's overrides applied). */
  base::Ref<sim::BalanceData> balance;
  base::Ref<sim::ModeData> mode;
  base::Array<base::Ref<RosterEntry>> roster;
  /**
   * The price function's coefficients in effect (content/pricing.json as the server loaded it). With them and
   * `balance` a client computes the same P(E) as the server for previews; the binding figure is a `quote`.
   */
  base::Ref<sim::PricingData> pricing;
  /** The automation level of this match (the room's level when it started). */
  AutomationLevelName automation;
};
CL_FIELDS(MatchStart, modeId, mapId, seat, team, tickRate, windowTicks, map, balance, mode, roster, pricing, automation);

CL_ENUM(MatchLoadingPhase, loading, countdown, running);
/**
 * The match before its clock runs. After `start` every human loads the match; the clock starts when all of them said
 * `ready`, after a short countdown. A player whose loading makes no progress for a while, or takes too long altogether,
 * is no longer waited for and joins when done. Sent after `start`, on every change until the clock runs, and once more
 * when it runs.
 */
struct MatchLoading {
  /** "loading": waiting for players; "countdown": the clock starts in `ms`; "running": it runs (a player joins late). */
  MatchLoadingPhase phase;
  /** Loading: milliseconds until the match starts at the latest, without the players still loading (it moves on while
   * they make progress). Countdown: until the clock starts. */
  double ms;
  /** By seat: how far its player has loaded, 0 to 1; 1 for a bot and for a player who is ready. */
  base::Array<double> progress;
  /** By seat: the player said `ready` (bots are ready at once). */
  base::Array<bool> ready;
};
CL_FIELDS(MatchLoading, phase, ms, progress, ready);

CL_ENUM(ErrorCode, badJson, badMessage, tooLarge, binary, version, helloFirst, unknownMode, unknownMap, unknownRoom, roomFull, serverFull, notInRoom,
        notHost, notInLobby, badSeat, seatTaken, noHumans, notRunning, notSeated, badCommand, rateLimited, matchOver,
        /** The ticket in a hello was unknown, used or expired. */
        badTicket,
        /** Queues and parties need an account; this server has none, or the connection is a guest's or signed out. */
        accountRequired, inRoom, inQueue, notQueued, queueRoom, unknownParty, partyFull, notLeader, partyTooLarge, partyNotReady,
        /** A script claim asks for more than the room's automation level permits. */
        scriptLevel, internal);

CL_ENUM(ServerMessageTag, welcome, room, party, queue, result, lobby, start, loading, view, ack, error, pong);

struct ViewMessage {
  ServerMessageTag t = ServerMessageTag::view;
  /** True: `s` is a full snapshot. False: `s` is a delta against the previous view message on this connection. */
  bool key;
  // Snapshot | SnapshotDelta: both are the JSON object itself (protocol/snapshot.h).
  base::JsonObject s;
  /** What the player perceived during the window that just ended; never delta-encoded. */
  base::Array<sim::ViewEvent> e;
};
CL_FIELDS(ViewMessage, t, key, s, e);
CL_TAG(ViewMessage, t);

/** `account` is true if the connection proved an account with its ticket; `name` is then the account's name. */
struct ServerMessageWelcome {
  ServerMessageTag t = ServerMessageTag::welcome;
  double v;
  std::string token;
  std::string name;
  base::Array<base::Ref<ModeInfo>> modes;
  base::Opt<bool> account = base::none;
};
CL_FIELDS(ServerMessageWelcome, t, v, token, name, modes, account);
CL_TAG(ServerMessageWelcome, t);

struct ServerMessageRoom {
  ServerMessageTag t = ServerMessageTag::room;
  base::Ref<RoomInfo> room;
};
CL_FIELDS(ServerMessageRoom, t, room);
CL_TAG(ServerMessageRoom, t);

/** The client's party, or null (none, left, dissolved). */
struct ServerMessageParty {
  ServerMessageTag t = ServerMessageTag::party;
  base::Null<base::Ref<PartyInfo>> party;
};
CL_FIELDS(ServerMessageParty, t, party);
CL_TAG(ServerMessageParty, t);

/** The client's search, or null (not searching: never started, cancelled, or a match was found). */
struct ServerMessageQueue {
  ServerMessageTag t = ServerMessageTag::queue;
  base::Null<base::Ref<QueueStatus>> queue;
};
CL_FIELDS(ServerMessageQueue, t, queue);
CL_TAG(ServerMessageQueue, t);

struct ServerMessageResult {
  ServerMessageTag t = ServerMessageTag::result;
  base::Ref<MatchResult> result;
};
CL_FIELDS(ServerMessageResult, t, result);
CL_TAG(ServerMessageResult, t);

/** The client is in no room (after leave, or when its room closed). */
struct ServerMessageLobby {
  ServerMessageTag t = ServerMessageTag::lobby;
};
CL_FIELDS(ServerMessageLobby, t);
CL_TAG(ServerMessageLobby, t);

struct ServerMessageStart {
  ServerMessageTag t = ServerMessageTag::start;
  base::Ref<MatchStart> match;
};
CL_FIELDS(ServerMessageStart, t, match);
CL_TAG(ServerMessageStart, t);

struct ServerMessageLoading {
  ServerMessageTag t = ServerMessageTag::loading;
  base::Ref<MatchLoading> loading;
};
CL_FIELDS(ServerMessageLoading, t, loading);
CL_TAG(ServerMessageLoading, t);

/**
 * Command `n` was accepted into window `w`; it takes effect at tick (w + 1) * windowTicks. `q` is its sequence
 * number in the rules core, which is what a later `rejected` event names.
 */
struct ServerMessageAck {
  ServerMessageTag t = ServerMessageTag::ack;
  double n;
  double w;
  double q;
};
CL_FIELDS(ServerMessageAck, t, n, w, q);
CL_TAG(ServerMessageAck, t);

struct ServerMessageError {
  ServerMessageTag t = ServerMessageTag::error;
  ErrorCode code;
  base::Opt<double> n = base::none;
  base::Opt<std::string> detail = base::none;
};
CL_FIELDS(ServerMessageError, t, code, n, detail);
CL_TAG(ServerMessageError, t);

struct ServerMessagePong {
  ServerMessageTag t = ServerMessageTag::pong;
  double c;
  double tick;
};
CL_FIELDS(ServerMessagePong, t, c, tick);
CL_TAG(ServerMessagePong, t);

using ServerMessage =
    base::Union<ServerMessageWelcome, ServerMessageRoom, ServerMessageParty, ServerMessageQueue, ServerMessageResult, ServerMessageLobby,
                ServerMessageStart, ServerMessageLoading, ViewMessage, ServerMessageAck, ServerMessageError, ServerMessagePong>;

using ServerMessageType = ServerMessageTag;

}  // namespace cl::protocol
