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
  /** How long a session waits for a reconnect after its connection dropped. */
  double reconnectGraceMs;
  double heartbeatMs;
};
CL_FIELDS(Limits, maxConnections, maxRooms, maxMembersPerRoom, messagesPerSecond, messageBurst, maxDrops, maxFrameBytes, reconnectGraceMs,
          heartbeatMs);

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
  base::Opt<double> reconnectGraceMs = base::none;
  base::Opt<double> heartbeatMs = base::none;
};
CL_FIELDS(LimitsPatch, maxConnections, maxRooms, maxMembersPerRoom, messagesPerSecond, messageBurst, maxDrops, maxFrameBytes, reconnectGraceMs,
          heartbeatMs);

/** `Partial<LoadingTimes>`. */
struct LoadingTimesPatch {
  base::Opt<double> stallMs = base::none;
  base::Opt<double> capMs = base::none;
  base::Opt<double> countdownMs = base::none;
};
CL_FIELDS(LoadingTimesPatch, stallMs, capMs, countdownMs);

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
  /** The server is behind a reverse proxy of the operator: take the caller's address from X-Forwarded-For. */
  base::Opt<bool> trustProxy = base::none;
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
CL_FIELDS(ServerOptions, port, host, speed, clock, loading, logDir, contentDir, limits, hooks, seed, log, trustProxy, allowedOrigins, singleRoom,
          announcePort, prepare);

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
};

base::Ref<RunningServer> startServer(base::Opt<base::Ref<ServerOptions>> options = base::none);

}  // namespace cl::server
