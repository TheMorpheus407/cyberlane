// A room: a code, a mode and map, members, seats, and at most one running match. Free seats are played by the
// mode's default bots, which run in the server behind the same filtered view a remote client receives.
#pragma once

#include <string>

#include "base/base.h"
#include "protocol/account.h"
#include "protocol/messages.h"
#include "server/catalog.h"
#include "server/hands.h"
#include "server/loading.h"
#include "server/match.h"
#include "sim/content/data.h"

namespace cl::server {

class Session;
class Room;

struct RoomServices {
  base::Ref<ContentCatalog> catalog;
  double speed;
  /** The matches' clock; real time if absent. */
  base::Opt<base::Ref<MatchClock>> clock = base::none;
  /** How long a match waits for its players to load, and its countdown (loading.ts). */
  base::Ref<LoadingTimes> loading;
  base::Null<std::string> logDir;
  base::Fn<double()> nextSeed;
  base::Fn<void(std::string line)> log;
  double maxMembers;
  /** Limits::startDelayMs and Limits::addressOneTeam. */
  double startDelayMs = 0;
  bool addressOneTeam = false;
  /** The limits of the logs in `logDir`; none if absent. */
  base::Opt<base::Ref<MatchLogStore>> logStore = base::none;
  /** Whether the server can take on this room's match now (its capacity); absent: always. */
  base::Opt<base::Fn<bool(base::Ref<Room> room)>> admits = base::none;
  base::Opt<base::Fn<void(base::Ref<Room> room, base::Ref<LiveMatch> match)>> onMatchStart = base::none;
  base::Opt<base::Fn<void(base::Ref<Room> room, base::Ref<LiveMatch> match)>> onBoundary = base::none;
  base::Opt<base::Fn<void(base::Ref<Room> room, base::Ref<LiveMatch> match)>> onMatchEnd = base::none;
  /** A match of a queue room ended or was aborted; called before the room forgets who sat where. */
  base::Opt<base::Fn<void(base::Ref<Room> room, base::Ref<LiveMatch> match)>> onQueueMatchEnd = base::none;
};
CL_FIELDS(RoomServices, catalog, speed, clock, loading, logDir, nextSeed, log, maxMembers, startDelayMs, addressOneTeam, logStore, admits,
          onMatchStart, onBoundary, onMatchEnd, onQueueMatchEnd);

/** The Program builds of packages/botclient/src/builds.ts that free seats get with the bot style "programs". */
base::Array<std::string> PROGRAM_BOT_ROTATION();

CL_ENUM(RoomLastWinner, A, B, draw);
CL_ENUM(RoomKind, custom, queue);
CL_ENUM(RoomState, lobby, running);

struct BotForResult {
  std::string bot;
  std::string lane;
};
CL_FIELDS(BotForResult, bot, lane);

class Room : public base::Self {
 public:
  std::string modeId;
  std::string mapId;
  /** Who plays the free seats. */
  protocol::BotStyle bots = protocol::BotStyle::default_;
  base::Null<base::Ref<Session>> host = base::none;
  const base::Array<base::Ref<Session>> members = {};
  /** Who plays which seat. Kept through the match, so that a reconnect finds its seat. */
  base::Array<base::Null<base::Ref<Session>>> seats;
  base::Null<base::Ref<LiveMatch>> match = base::none;

 private:
  /** The running match's start: who has loaded, the countdown, the clock (kept until the match ends). */
  base::Null<base::Ref<LoadingGate>> loading = base::none;

 public:
  base::Null<RoomLastWinner> lastWinner = base::none;

 private:
  /** Tokens of the humans seated when the match started, by seat: they get their seat back if they rejoin. */
  base::Array<base::Null<std::string>> owners = {};
  /** The Operative of every seat while a match runs (fixed at the start, so that a reconnect sees the same cast). */
  base::Array<protocol::FigureId> matchFigures = {};

 public:
  /**
   * The automation level: what scripts may do in this room (spec v3, section 5). A queue room has the level of its
   * mode (content/modes.json, the server's configuration). A free room starts with the level of its mode, which is
   * "full" in every scripted mode, so scripts are allowed unless the host says otherwise; the host may set any
   * level. The official client keeps to it; the server cannot check it (it cannot tell a hand from a script), it only
   * notes input that no hand produces (hands.h).
   */
  protocol::AutomationLevelName automation;

 private:
  /** The level and the script claims of the running match, fixed at its start. */
  protocol::AutomationLevelName matchAutomation = protocol::AutomationLevelName::full;
  base::Array<base::Null<base::Ref<protocol::ScriptClaim>>> matchScripts = {};
  /** By seat, what the input of its human looks like (hands.h); empty where the level leaves orders to scripts. */
  base::Array<base::Null<base::Ref<HandWatch>>> hands = {};
  /** When the host last changed what is played, with others in the room (base::nowMs); 0: never. */
  double changedAt = 0;
  /** The log has the line about players of one address in opposite teams (saySharedAddress) for this match. */
  bool sharedAddressSaid = false;

 public:
  /**
   * "custom": opened by a player for free play, never rated. "queue": made by the matchmaker (queue.ts): seats and
   * bots are fixed, nobody is host, the result is booked.
   */
  RoomKind kind = RoomKind::custom;
  /** Queue rooms of a ranked mode. */
  bool ranked = false;
  /** Queue rooms: the bot type the matchmaker chose per seat (null: a human's seat). */
  base::Null<base::Array<base::Null<std::string>>> fixedBots = base::none;
  /** Queue rooms: the tier shown next to a seat's player (ranked modes). */
  base::Array<base::Null<std::string>> seatTiers = {};
  /** Account ids of the humans seated when the match started, by seat (null: guest or bot). */
  base::Array<base::Null<std::string>> seatAccounts = {};
  /** Seats whose human gave the seat up during the match and has not come back. */
  base::Array<bool> leftSeats = {};
  /** The session that held each seat last during the match, also after it left (it is told the result). */
  base::Array<base::Null<base::Ref<Session>>> lastOnSeat = {};
  const std::string code;
  /** The address (callers.h) the room was opened from: its rooms and matches count there. */
  std::string openedFrom;
  /** When a member last sent anything but a ping, or the match started or ended (base::nowMs). */
  double activeAt = base::nowMs();

 private:
  const base::Ref<RoomServices> services;

 public:
  Room(std::string code, base::Ref<RoomServices> services, std::string modeId, std::string mapId);

 private:
  /** The claim of a seated player as the room shows it: only while it stays within the room's level. */
  base::Null<base::Ref<protocol::ScriptClaim>> claimOf(base::Ref<Session> s, double seat);

 public:
  /** A player says which script package their client will run (or none). Only before the match. */
  base::Null<protocol::ErrorCode> claimScript(base::Ref<Session> s, base::Null<base::Ref<protocol::ScriptClaim>> script);
  base::Ref<sim::ModeData> mode();
  RoomState state();
  bool full();
  base::Null<double> seatOf(base::Ref<Session> s);

 private:
  base::Ref<BotForResult> botFor(double seat);
  sim::TeamName teamOf(double seat);

 public:
  /**
   * The Operative of every seat. A seated human plays the figure they chose; every other seat (bots, humans without a
   * choice) takes the figures in the order of FIGURES, leaving out those the seated humans chose while there are
   * enough left, so that bots look different from the humans and from each other. Two humans may choose the same.
   */
  base::Array<protocol::FigureId> figures();
  /** A player picks the Operative they play; it follows them to any seat. Only before the match. */
  base::Null<protocol::ErrorCode> chooseFigure(base::Ref<Session> s, protocol::FigureId figure);
  base::Ref<protocol::RoomInfo> info(base::Ref<Session> viewer);

 private:
  /** Gives a member the name the room shows: its own, with a number behind it if another member has that already. */
  void nameMember(base::Ref<Session> s);
  base::Ref<protocol::SeatInfoHuman> humanInfo(base::Ref<Session> s, double seat);

 public:
  void broadcast();
  void add(base::Ref<Session> s);
  /**
   * A new connection of the same account takes over an older session's place: membership, seat, host role. The
   * room never sees the member leave, so a running match goes on and nobody is marked as having left.
   */
  void handover(base::Ref<Session> old, base::Ref<Session> s);
  /** Queue rooms: puts a member on the seat the matchmaker chose. */
  void place(base::Ref<Session> s, double seat);

 private:
  /**
   * First free seat on the team with fewer humans; where Limits::addressOneTeam holds, on the team the player's address
   * plays in already, and none if that has no free seat.
   */
  void autoSeat(base::Ref<Session> s);
  /**
   * Whether two seated players of one address face each other while somebody of another address plays too; if `s` is
   * given, whether its address would with `s` on `seat`. One person with two clients would see both teams' sight.
   * Players of one address among themselves deceive nobody: a family plays against each other as it likes.
   */
  bool sharedAddress(base::Null<base::Ref<Session>> s = base::none, double seat = -1);

 public:
  void remove(base::Ref<Session> s);
  /** A guest changed its name. */
  void rename(base::Ref<Session> s, std::string name);
  base::Null<protocol::ErrorCode> configure(base::Ref<Session> by, std::string modeId, std::string mapId,
                                            base::Opt<protocol::BotStyle> bots = base::none,
                                            base::Opt<protocol::AutomationLevelName> automation = base::none);
  base::Null<protocol::ErrorCode> takeSeat(base::Ref<Session> s, base::Null<double> seat);
  base::Null<protocol::ErrorCode> start(base::Ref<Session> by);
  /** Milliseconds until the host may start, after a change the others are to see first; 0: now. */
  double startsIn();
  /** The match accepted an order of this seat's human (hands.h). */
  void ordered(double seat, const sim::Command& cmd);
  /** Starts the match with the seats as they are. Queue rooms are started by the matchmaker, others by their host. */
  void begin();

 private:
  /** One line per match if sharedAddress() holds: at the start, and when a player comes back, maybe over another line. */
  void saySharedAddress();
  void sendLoading();

 public:
  /** A seated player's loading progress (`progress`) or its word that it is ready (`null`). */
  base::Null<protocol::ErrorCode> loaded(base::Ref<Session> s, base::Null<double> progress);
  /** What a seated player is told when the match starts, or again after a reconnect. */
  base::Ref<protocol::MatchStart> matchStart(double seat);
  /**
   * After a reconnect into a running match: the start message again and where the start stands, then a full view: the
   * start's at once while the clock waits, else at the next boundary. While the others still load, the new page is
   * waited for again.
   */
  void resume(base::Ref<Session> s);

 private:
  void ended(base::Ref<LiveMatch> m);

 public:
  void close();
};

}  // namespace cl::server
