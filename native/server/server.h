// The match server: HTTP (health), WebSocket connections, sessions, rooms.
// Every client frame is size-checked, rate-limited and validated before anything acts on it; whatever a client
// sends, the worst it gets back is an error message or a closed connection.
//
// (packages/server/src/server.ts on native/net. What differs is in port/design/port-host.md, "server": the server
// binds before startServer returns, static files and the account API are gone, and the accounts service is asked
// through server/accounts.h. Until that service has its own program the server runs without accounts: guests and
// rooms for free play, as the TypeScript server does without --accounts-db.)
#pragma once

#include <string>

#include "base/base.h"
#include "server/loading.h"
#include "server/match.h"
#include "server/room.h"

namespace cl::server {

struct Limits {
  double maxConnections;
  double maxRooms;
  double maxMembersPerRoom;
  /** Token bucket per connection: sustained messages per second and burst size. */
  double messagesPerSecond;
  double messageBurst;
  /** Dropped messages (rate limit) after which the connection is closed. */
  double maxDrops;
  /** Hard frame limit enforced by the WebSocket layer (the connection is closed above it). */
  double maxFrameBytes;
  /**
   * Token buckets of bytes, per connection and per address, sustained per second and at once; 0 per second: no limit.
   * One thread plays every match, and what a message costs it goes by its size: a build of 48 KB takes 15 to 25 ms to
   * read and price on a Ryzen 7 5700X3D, most of the 33 ms a tick has. The burst holds the largest build's quote and
   * commit. `addressBytesAtOnce` is what an address may send in one go, back a fifth of a second later: commands are
   * played at the end of a window, and several of the largest builds in one window, saved up for, would hold every match
   * up at once. 0: no such limit.
   */
  double bytesPerSecond;
  double bytesBurst;
  double addressBytesPerSecond;
  double addressBytesBurst;
  double addressBytesAtOnce;
  /** How long a session in a room waits for a reconnect after its connection dropped. */
  double reconnectGraceMs;
  double heartbeatMs;
  /** The same for a session without a room, which has nothing to come back to. */
  double lobbyGraceMs;
  /** How long a connection may stay open without a session (a hello that was accepted). */
  double helloMs;
  /**
   * Seats of all running matches together, bots included. One thread plays every match, and a match costs by its seats:
   * a 4v4 with bots 9 to 12 % of a fast core. Above the limit a start is refused (`serverFull`). 0: no limit.
   */
  double maxSeats;
  /** Per address (callers.h), 0 for no limit: open connections, rooms opened from it, seats of the matches in those. */
  double maxAddressConnections;
  double maxAddressRooms;
  double maxAddressSeats;
  /** Per address and minute, 0 for no limit: connections, new players, wrong room codes, changes of rooms. */
  double addressConnectionsPerMinute;
  double addressSessionsPerMinute;
  double addressWrongCodesPerMinute;
  double addressRoomChangesPerMinute;
  /** A room without a match is closed, and a match ended, once no member has done anything for this long; 0: never. */
  double idleRoomMs;
  double idleMatchMs;
  /** Bytes of one match log and of all together; 0: no limit. */
  double maxMatchLogBytes;
  double maxLogBytes;
  /** After the host changed the mode, the map or the automation level with others in the room, no start for this long; 0: at once. */
  double startDelayMs;
  /** Players of one address play in one team as long as somebody of another address plays with them (Room::sharedAddress). */
  bool addressOneTeam;
};
CL_FIELDS(Limits, maxConnections, maxRooms, maxMembersPerRoom, messagesPerSecond, messageBurst, maxDrops, maxFrameBytes, bytesPerSecond, bytesBurst,
          addressBytesPerSecond, addressBytesBurst, addressBytesAtOnce, reconnectGraceMs, heartbeatMs, lobbyGraceMs, helloMs, maxSeats,
          maxAddressConnections, maxAddressRooms, maxAddressSeats, addressConnectionsPerMinute, addressSessionsPerMinute, addressWrongCodesPerMinute,
          addressRoomChangesPerMinute, idleRoomMs, idleMatchMs, maxMatchLogBytes, maxLogBytes, startDelayMs, addressOneTeam);

base::Ref<Limits> DEFAULT_LIMITS();

/** `Partial<Limits>`: the limits a caller sets; the others are DEFAULT_LIMITS's. */
struct LimitsPatch {
  base::Opt<double> maxConnections = base::none;
  base::Opt<double> maxRooms = base::none;
  base::Opt<double> maxMembersPerRoom = base::none;
  base::Opt<double> messagesPerSecond = base::none;
  base::Opt<double> messageBurst = base::none;
  base::Opt<double> maxDrops = base::none;
  base::Opt<double> maxFrameBytes = base::none;
  base::Opt<double> bytesPerSecond = base::none;
  base::Opt<double> bytesBurst = base::none;
  base::Opt<double> addressBytesPerSecond = base::none;
  base::Opt<double> addressBytesBurst = base::none;
  base::Opt<double> addressBytesAtOnce = base::none;
  base::Opt<double> reconnectGraceMs = base::none;
  base::Opt<double> heartbeatMs = base::none;
  base::Opt<double> lobbyGraceMs = base::none;
  base::Opt<double> helloMs = base::none;
  base::Opt<double> maxSeats = base::none;
  base::Opt<double> maxAddressConnections = base::none;
  base::Opt<double> maxAddressRooms = base::none;
  base::Opt<double> maxAddressSeats = base::none;
  base::Opt<double> addressConnectionsPerMinute = base::none;
  base::Opt<double> addressSessionsPerMinute = base::none;
  base::Opt<double> addressWrongCodesPerMinute = base::none;
  base::Opt<double> addressRoomChangesPerMinute = base::none;
  base::Opt<double> idleRoomMs = base::none;
  base::Opt<double> idleMatchMs = base::none;
  base::Opt<double> maxMatchLogBytes = base::none;
  base::Opt<double> maxLogBytes = base::none;
  base::Opt<double> startDelayMs = base::none;
  base::Opt<bool> addressOneTeam = base::none;
};
CL_FIELDS(LimitsPatch, maxConnections, maxRooms, maxMembersPerRoom, messagesPerSecond, messageBurst, maxDrops, maxFrameBytes, bytesPerSecond,
          bytesBurst, addressBytesPerSecond, addressBytesBurst, addressBytesAtOnce, reconnectGraceMs, heartbeatMs, lobbyGraceMs, helloMs, maxSeats,
          maxAddressConnections, maxAddressRooms, maxAddressSeats, addressConnectionsPerMinute, addressSessionsPerMinute, addressWrongCodesPerMinute,
          addressRoomChangesPerMinute, idleRoomMs, idleMatchMs, maxMatchLogBytes, maxLogBytes, startDelayMs, addressOneTeam);

/** `Partial<LoadingTimes>`. */
struct LoadingTimesPatch {
  base::Opt<double> stallMs = base::none;
  base::Opt<double> capMs = base::none;
  base::Opt<double> countdownMs = base::none;
  base::Opt<double> step = base::none;
};
CL_FIELDS(LoadingTimesPatch, stallMs, capMs, countdownMs, step);

struct ServerHooks {
  base::Opt<base::Fn<void(base::Ref<Room> room, base::Ref<LiveMatch> match)>> matchStart = base::none;
  /** Called at every window boundary of every match, right after the views were sent. */
  base::Opt<base::Fn<void(base::Ref<Room> room, base::Ref<LiveMatch> match)>> boundary = base::none;
  base::Opt<base::Fn<void(base::Ref<Room> room, base::Ref<LiveMatch> match)>> matchEnd = base::none;
};
CL_FIELDS(ServerHooks, matchStart, boundary, matchEnd);

struct ServerOptions {
  /** 0 picks a free port. */
  base::Opt<double> port = base::none;
  /** Interface to bind; the default keeps the server local. */
  base::Opt<std::string> host = base::none;
  /** Clock speed of matches; 1 is real time. */
  base::Opt<double> speed = base::none;
  /** The matches' clock (tests move it themselves); real time if absent. */
  base::Opt<base::Ref<MatchClock>> clock = base::none;
  /** How long a match waits for its players to load, and its countdown (loading.h). */
  base::Opt<base::Ref<LoadingTimesPatch>> loading = base::none;
  /** Directory for command logs, or null for none. */
  base::Opt<base::Null<std::string>> logDir = base::none;
  base::Opt<std::string> contentDir = base::none;
  base::Opt<base::Ref<LimitsPatch>> limits = base::none;
  base::Opt<base::Ref<ServerHooks>> hooks = base::none;
  /** Fixed seed for every match (tests); random otherwise. */
  base::Opt<double> seed = base::none;
  base::Opt<base::Fn<void(std::string line)>> log = base::none;
  /** The server is behind a reverse proxy of the operator: take the caller's address from X-Forwarded-For's last entry. */
  base::Opt<bool> trustProxy = base::none;
  /** Answer /status to everybody; absent: only to this machine. */
  base::Opt<bool> publicStatus = base::none;
  /** Web origins whose pages may open the WebSocket (browsers always send an Origin header); absent: any. */
  base::Opt<base::Array<std::string>> allowedOrigins = base::none;
  /**
   * A game hosted for the local network: the server holds one room. Its first player opens it; everybody who
   * connects after that is put into it at once (nobody types a room code), and a full room turns them away.
   */
  base::Opt<bool> singleRoom = base::none;
  /** Announces the room to the local network once a second on this UDP port (net/lan.h); absent: no announcements. */
  base::Opt<double> announcePort = base::none;
  /** Before it listens the server builds what the matches of every mode and map share, so that no start has to. */
  base::Opt<bool> prepare = base::none;
};
CL_FIELDS(ServerOptions, port, host, speed, clock, loading, logDir, contentDir, limits, hooks, seed, log, trustProxy, publicStatus, allowedOrigins,
          singleRoom, announcePort, prepare);

class RunningServer {
 public:
  virtual ~RunningServer() = default;
  double port = 0;
  std::string host;
  /** ws://host:port/ws */
  std::string wsUrl;
  std::string httpUrl;
  virtual base::Array<base::Ref<Room>> rooms() = 0;
  virtual double sessions() = 0;
  virtual double connections() = 0;
  /** Stops listening, ends every match (aborted) and every connection. */
  virtual void close() = 0;
  /**
   * Ends the server in order: from now on no new room, match or player; running matches may go on for `drainMs`; then
   * every room is closed and every client told so with close code 1001 and a reason, and `done` is called, once, from
   * the loop, to `close()` what is left. Called again it stops waiting for the matches.
   */
  virtual void shutdown(double drainMs, base::Fn<void()> done) = 0;
};

base::Ref<RunningServer> startServer(base::Opt<base::Ref<ServerOptions>> options = base::none);

}  // namespace cl::server
