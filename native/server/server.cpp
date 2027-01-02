// The match server: HTTP (health), WebSocket connections, sessions, rooms.
// Every client frame is size-checked, rate-limited and validated before anything acts on it; whatever a client
// sends, the worst it gets back is an error message or a closed connection.
#include "server/server.h"

#include <exception>

#include "net/http.h"
#include "net/lan.h"
#include "net/loop.h"
#include "net/websocket.h"
#include "protocol/codec.h"
#include "protocol/messages.h"
#include "protocol/validate.h"
#include "server/callers.h"
#include "server/catalog.h"
#include "server/random.h"
#include "server/session.h"
#include "sim/systems/transaction.h"

namespace cl::server {

namespace {

/** How long a connection the server closed may take to answer before it is dropped. */
constexpr double CLOSE_GRACE_MS = 5000;
/** The same at the server's end: a moment if it is to end at once, longer if it had time to wait for matches. */
constexpr double LAST_WORD_MS = 300;
constexpr double LAST_WORD_DRAINED_MS = 2000;
/** The HTTP side takes no bodies, and a request line with its headers arrives at once. */
constexpr double REQUEST_TIMEOUT_MS = 10000;
/** What a message costs of its address's room changes (Limits::addressRoomChangesPerMinute). */
constexpr double CREATE_COST = 5;
constexpr double START_COST = 10;

/** Per-connection state: the rate limiter and the session once the client said hello. */
struct Connection {
  base::Ref<net::WebSocket> ws;
  /** The address it counts for. */
  base::Ref<Caller> caller;
  base::Null<base::Ref<Session>> session;
  double tokens;
  double refilledAt;
  /** Bytes it may still send (Limits::bytesPerSecond). */
  base::Ref<Bucket> bytes;
  double drops;
  double lastErrorAt;
  bool alive;
  double openedAt;
  /** When the server first saw it closing; 0 while it is open. */
  double closingAt;
};
CL_FIELDS(Connection, ws, caller, session, tokens, refilledAt, bytes, drops, lastErrorAt, alive, openedAt, closingAt);

class StartServerObject : public RunningServer, public base::Self {
 public:
  explicit StartServerObject(base::Ref<ServerOptions> options)
      : options(options),
        limits(mergeLimits(options)),
        log(options->log.has() ? *options->log : base::Fn<void(std::string)>([](std::string line) { base::consoleLog(line); })),
        catalog(options->contentDir.has() ? base::create<ContentCatalog>(*options->contentDir) : base::create<ContentCatalog>()),
        hooks(options->hooks.has() ? *options->hooks : base::make<ServerHooks>({})),
        allowedOrigins(options->allowedOrigins),
        callers(base::make<CallerLimits>({.newConnectionsPerMinute = limits->addressConnectionsPerMinute,
                                          .newSessionsPerMinute = limits->addressSessionsPerMinute,
                                          .wrongCodesPerMinute = limits->addressWrongCodesPerMinute,
                                          .roomChangesPerMinute = limits->addressRoomChangesPerMinute,
                                          .bytesPerMinute = limits->addressBytesPerSecond * 60,
                                          .bytesBurst = limits->addressBytesBurst,
                                          .bytesAtOnce = limits->addressBytesAtOnce})) {
    this->host = options->host.orElse("127.0.0.1");
  }

  /** What the constructor cannot do: everything that hands out a reference to this object. */
  void open() {
    const auto self = base::self(this);
    const base::Ref<LoadingTimes> defaults = DEFAULT_LOADING();
    const base::Ref<LoadingTimes> loading = base::make<LoadingTimes>(*defaults);
    if (options->loading.has()) {
      const base::Ref<LoadingTimesPatch> patch = *options->loading;
      if (patch->stallMs.has()) loading->stallMs = *patch->stallMs;
      if (patch->capMs.has()) loading->capMs = *patch->capMs;
      if (patch->countdownMs.has()) loading->countdownMs = *patch->countdownMs;
      if (patch->step.has()) loading->step = *patch->step;
    }
    const base::Opt<double> fixedSeed = options->seed;
    base::Opt<base::Ref<MatchLogStore>> logStore = base::none;
    if (options->logDir.has() && options->logDir->has()) {
      const auto store = base::create<MatchLogStore>(**options->logDir, limits->maxMatchLogBytes, limits->maxLogBytes);
      logStore = store;
      if (!store->problem.empty()) log(base::cat(store->problem, ": matches are played without a log"));
      if (store->deleted > 0) log(base::cat("deleted ", store->deleted, " old match logs to stay below the limit of all logs"));
    }
    // The rooms hold these services and the server holds the rooms: what is called back holds the server weakly.
    const base::WeakRef<StartServerObject> weak = self;
    const auto matchEnd = hooks->matchEnd;
    services = base::make<RoomServices>({
        .catalog = catalog,
        .speed = options->speed.orElse(1),
        .clock = options->clock,
        .loading = loading,
        .logDir = options->logDir.has() ? *options->logDir : base::Null<std::string>(base::none),
        .nextSeed = [fixedSeed]() { return fixedSeed.has() ? *fixedSeed : randomInt(1, 2147483647); },
        .log = log,
        .maxMembers = limits->maxMembersPerRoom,
        .startDelayMs = limits->startDelayMs,
        .addressOneTeam = limits->addressOneTeam,
        .logStore = logStore,
        .admits =
            [weak](base::Ref<Room> room) {
              const auto server = weak.lock();
              return server && server->whyNoMatch(room).empty();
            },
        .onMatchStart = hooks->matchStart,
        .onBoundary = hooks->boundary,
        .onMatchEnd =
            [weak, matchEnd](base::Ref<Room> room, base::Ref<LiveMatch> match) {
              if (const auto server = weak.lock()) {
                server->lateTicks += match->stats->lateTicks;
                server->lateResets += match->stats->lateResets;
              }
              if (matchEnd.has()) (*matchEnd)(room, match);
            },
    });

    if (options->prepare.orElse(false)) prepare();

    http = net::createServer(base::make<net::HttpServerOptions>({.maxBodyBytes = 0, .requestTimeout = REQUEST_TIMEOUT_MS}));
    http->onRequest([self](base::Ref<net::HttpRequest> req, base::Ref<net::HttpResponse> res) { self->onRequest(req, res); });
    http->onUpgrade([self](base::Ref<net::HttpRequest> req, base::Ref<net::Upgrade> up) { self->onUpgrade(req, up); });
    http->listen(options->port.orElse(0), this->host);
    this->port = http->port();
    const std::string urlHost = base::includes(this->host, ":") ? base::cat("[", this->host, "]") : this->host;
    this->wsUrl = base::cat("ws://", urlHost, ":", this->port, "/ws");
    this->httpUrl = base::cat("http://", urlHost, ":", this->port, "/");

    heartbeat = net::setInterval([self] { self->beat(); }, limits->heartbeatMs);
    heartbeat->unref();
    double shortest = 20000;
    for (const double ms : {limits->helloMs, limits->idleRoomMs, limits->idleMatchMs})
      if (ms > 0) shortest = base::min(shortest, ms);
    sweeping = net::setInterval([self] { self->sweep(); }, shortest / 4);
    sweeping->unref();

    if (options->announcePort.has()) {
      // A machine without a network, or one that gives no socket, still hosts: its players join by address.
      try {
        announcer = net::createLanAnnouncer();
        announcing = net::setInterval([self] { self->announce(); }, 1000);
        (*announcing)->unref();
      } catch (const base::Error& err) {
        log(base::cat("no announcements to the local network: ", err.message()));
      }
    }
  }

  base::Array<base::Ref<Room>> rooms() override { return roomsByCode.values().toArray(); }
  double sessions() override { return sessionsByToken.size(); }
  double connections() override { return conns.size(); }

  void close() override {
    if (closed) return;
    closed = true;
    net::clearInterval(heartbeat);
    net::clearInterval(sweeping);
    net::clearInterval(waiting);
    done = nullptr;
    if (announcing.has()) net::clearInterval(*announcing);
    announcer = base::none;
    // Running matches are aborted here.
    for (const auto& room : roomsByCode.values().toArray()) room->close();
    roomsByCode.clear();
    for (const auto& s : sessionsByToken.values().toArray()) {
      if (s->graceTimer) net::clearTimeout(*s->graceTimer);
      s->graceTimer = base::none;
    }
    sessionsByToken.clear();
    for (const auto& conn : conns.values().toArray()) conn->ws->terminate();
    conns.clear();
    http->close();
    http->closeAllConnections();
    // The handlers hold this object, which holds the HTTP server: let go of them, or the two keep each other alive.
    http->onRequest(nullptr);
    http->onUpgrade(nullptr);
  }

  void shutdown(double drainMs, base::Fn<void()> done) override {
    if (closed || leaving) return;
    if (draining) return leave();
    draining = true;
    this->done = done;
    lastWordMs = drainMs > 0 ? LAST_WORD_DRAINED_MS : LAST_WORD_MS;
    if (drainMs <= 0 || matches() == 0) return leave();
    log(base::cat("no new matches from now on; ", matches(), " running may take up to ", base::round(drainMs / 1000), " s to end"));
    const double until = base::nowMs() + drainMs;
    const auto self = base::self(this);
    waiting = net::setInterval(
        [self, until] {
          if (self->matches() == 0 || base::nowMs() >= until) self->leave();
        },
        100);
  }

 private:
  /** Nobody waits yet: the time to build what every match needs. A pair that cannot be played fails its own rooms only. */
  void prepare() {
    for (const auto& mode : catalog->modeInfos()) {
      for (const auto& map : mode->maps) {
        try {
          catalog->basis(mode->id, map);
        } catch (const std::exception& err) {
          log(base::cat("mode ", mode->id, " on ", map, " cannot be played: ", err.what()));
        }
      }
    }
  }

  base::Ref<ServerOptions> options;
  base::Ref<Limits> limits;
  base::Fn<void(std::string)> log;
  base::Ref<ContentCatalog> catalog;
  base::Ref<ServerHooks> hooks;
  base::Opt<base::Array<std::string>> allowedOrigins;
  base::Ref<RoomServices> services;
  base::Map<std::string, base::Ref<Room>> roomsByCode;
  base::Map<std::string, base::Ref<Session>> sessionsByToken;
  base::Set<base::Ref<Connection>> conns;
  base::Ref<net::HttpServer> http;
  base::Ref<net::Timer> heartbeat;
  base::Opt<base::Ref<net::LanAnnouncer>> announcer = base::none;
  base::Opt<base::Ref<net::Timer>> announcing = base::none;
  bool closed = false;
  Callers callers;
  base::Ref<net::Timer> sweeping = nullptr;
  /** Lines about abuse, all addresses together: a flood of them is no flood of the log. */
  Bucket abuseLines = Bucket(60, 20);
  double abuseLinesLeftOut = 0;
  bool saidProxy = false;
  /** Of the matches that ended (MatchStats). */
  double lateTicks = 0;
  double lateResets = 0;
  double lateResetsSaid = 0;
  const double startedAt = base::nowMs();
  /** shutdown was called: no new rooms, matches and players. */
  bool draining = false;
  /** The matches had their time: every connection is being closed. */
  bool leaving = false;
  double lastWordMs = 0;
  base::Ref<net::Timer> waiting = nullptr;
  base::Fn<void()> done;

  /** The last step of shutdown: rooms closed, a close frame to everybody, and a moment for it to arrive. */
  void leave() {
    leaving = true;
    net::clearInterval(waiting);
    for (const auto& room : roomsByCode.values().toArray()) room->close();
    roomsByCode.clear();
    for (const auto& conn : conns.values().toArray()) conn->ws->close(net::CLOSE_GOING_AWAY, "the server is shutting down or restarting");
    const double until = base::nowMs() + lastWordMs;
    const auto self = base::self(this);
    waiting = net::setInterval(
        [self, until] {
          if (self->conns.size() > 0 && base::nowMs() < until) return;
          net::clearInterval(self->waiting);
          const auto done = self->done;
          self->done = nullptr;
          if (done) done();
        },
        10);
  }

  double matches() {
    return roomsByCode.values().toArray().filter([](base::Ref<Room> room) { return room->match.has(); }).length();
  }

  /** Seats of the running matches (all, or those of rooms opened from one address). */
  double seatsInPlay(base::Opt<std::string> address = base::none) {
    double seats = 0;
    for (const auto& room : roomsByCode.values())
      if (room->match && (!address.has() || room->openedFrom == *address)) seats += room->seats.length();
    return seats;
  }

  /** Why the server does not take on this room's match now, for its host; empty if it does. */
  std::string whyNoMatch(base::Ref<Room> room) {
    if (draining) return "the server is about to restart";
    const double more = room->seats.length();
    if (limits->maxSeats > 0 && seatsInPlay() + more > limits->maxSeats)
      return "the server is playing as many matches as it can; try again when one has ended";
    if (limits->maxAddressSeats > 0 && seatsInPlay(room->openedFrom) + more > limits->maxAddressSeats)
      return "too many matches from your address are running; try again when one has ended";
    return "";
  }

  /** What the host reads when its room does not start. The game knows these sentences (client/session/session.cpp). */
  std::string whyNoStart(base::Ref<Room> room, protocol::ErrorCode code) {
    if (code == protocol::ErrorCode::serverFull) return whyNoMatch(room);
    if (code == protocol::ErrorCode::rateLimited)
      return base::cat("The room was just changed. The others get a moment to see it: start again in ", base::ceil(room->startsIn() / 1000), " s.");
    if (code == protocol::ErrorCode::badSeat)
      return "Players of one address sit in opposite teams. On this server they play together when others play with them.";
    return "cannot start the match";
  }

  /** A line that names an address, for whoever has to stop its owner. */
  void abuse(const std::string& line) {
    if (!abuseLines.take()) {
      abuseLinesLeftOut++;
      return;
    }
    log(abuseLinesLeftOut > 0 ? base::cat(line, " (", abuseLinesLeftOut, " more lines about abuse left out before this one)") : line);
    abuseLinesLeftOut = 0;
  }

  /** What an operator watches: numbers only, nobody's name or address. */
  std::string status() {
    double late = lateTicks;
    double resets = lateResets;
    for (const auto& room : roomsByCode.values()) {
      if (!room->match) continue;
      late += (*room->match)->stats->lateTicks;
      resets += (*room->match)->stats->lateResets;
    }
    const base::JsonObject o;
    o.set("state", base::Json(draining ? "stopping" : "running"));
    o.set("uptimeSeconds", base::Json(base::floor((base::nowMs() - startedAt) / 1000)));
    o.set("connections", base::Json(conns.size()));
    o.set("maxConnections", base::Json(limits->maxConnections));
    o.set("sessions", base::Json(sessionsByToken.size()));
    o.set("rooms", base::Json(roomsByCode.size()));
    o.set("maxRooms", base::Json(limits->maxRooms));
    o.set("matches", base::Json(matches()));
    o.set("seats", base::Json(seatsInPlay()));
    o.set("maxSeats", base::Json(limits->maxSeats));
    o.set("lateTicks", base::Json(late));
    o.set("lateResets", base::Json(resets));
    return base::Json(o).stringify();
  }

  bool singleRoom() { return options->singleRoom.orElse(false); }

  /** The one room of a game hosted for the local network, if its host has opened it. */
  base::Opt<base::Ref<Room>> onlyRoom() {
    const auto rooms = roomsByCode.values().toArray();
    return rooms.length() > 0 ? base::Opt<base::Ref<Room>>(rooms[0]) : base::none;
  }

  /** A hosted game: whoever connects sits down in the host's room. Returns false if the room is full. */
  bool joinOnlyRoom(base::Ref<Connection> conn, base::Ref<Session> s) {
    const auto room = onlyRoom();
    if (!room.has() || s->room) return true;
    if ((*room)->full()) {
      sendError(conn, protocol::ErrorCode::roomFull, "the room is full");
      return false;
    }
    (*room)->add(s);
    return true;
  }

  /**
   * What a hosted game tells the local network once a second (net/lan.h): who hosts, on which port, what is played
   * and how many humans sit. One line of JSON; a client that does not know a field passes over it.
   */
  void announce() {
    const auto room = onlyRoom();
    if (!announcer.has() || !room.has() || !(*room)->host) return;
    const base::Ref<Room> r = *room;
    const base::JsonObject o;
    o.set("cyberlane", base::Json("lan"));
    o.set("v", base::Json(protocol::PROTOCOL_VERSION));
    o.set("port", base::Json(this->port));
    o.set("name", base::Json((*r->host)->name));
    o.set("mode", base::Json(r->modeId));
    o.set("map", base::Json(r->mapId));
    o.set("humans", base::Json(r->seats.filter([](base::Null<base::Ref<Session>> seat) { return seat.has(); }).length()));
    o.set("seats", base::Json(r->seats.length()));
    o.set("running", base::Json(r->state() == RoomState::running));
    (*announcer)->announce(base::Json(o).stringify(), *options->announcePort);
  }

  static base::Ref<Limits> mergeLimits(base::Ref<ServerOptions> options) {
    const base::Ref<Limits> defaults = DEFAULT_LIMITS();
    const base::Ref<Limits> out = base::make<Limits>(*defaults);
    if (!options->limits.has()) return out;
    const base::Ref<LimitsPatch> patch = *options->limits;
    if (patch->maxConnections.has()) out->maxConnections = *patch->maxConnections;
    if (patch->maxRooms.has()) out->maxRooms = *patch->maxRooms;
    if (patch->maxMembersPerRoom.has()) out->maxMembersPerRoom = *patch->maxMembersPerRoom;
    if (patch->messagesPerSecond.has()) out->messagesPerSecond = *patch->messagesPerSecond;
    if (patch->messageBurst.has()) out->messageBurst = *patch->messageBurst;
    if (patch->maxDrops.has()) out->maxDrops = *patch->maxDrops;
    if (patch->maxFrameBytes.has()) out->maxFrameBytes = *patch->maxFrameBytes;
    if (patch->bytesPerSecond.has()) out->bytesPerSecond = *patch->bytesPerSecond;
    if (patch->bytesBurst.has()) out->bytesBurst = *patch->bytesBurst;
    if (patch->addressBytesPerSecond.has()) out->addressBytesPerSecond = *patch->addressBytesPerSecond;
    if (patch->addressBytesBurst.has()) out->addressBytesBurst = *patch->addressBytesBurst;
    if (patch->addressBytesAtOnce.has()) out->addressBytesAtOnce = *patch->addressBytesAtOnce;
    if (patch->reconnectGraceMs.has()) out->reconnectGraceMs = *patch->reconnectGraceMs;
    if (patch->heartbeatMs.has()) out->heartbeatMs = *patch->heartbeatMs;
    if (patch->lobbyGraceMs.has()) out->lobbyGraceMs = *patch->lobbyGraceMs;
    if (patch->helloMs.has()) out->helloMs = *patch->helloMs;
    if (patch->maxSeats.has()) out->maxSeats = *patch->maxSeats;
    if (patch->maxAddressConnections.has()) out->maxAddressConnections = *patch->maxAddressConnections;
    if (patch->maxAddressRooms.has()) out->maxAddressRooms = *patch->maxAddressRooms;
    if (patch->maxAddressSeats.has()) out->maxAddressSeats = *patch->maxAddressSeats;
    if (patch->addressConnectionsPerMinute.has()) out->addressConnectionsPerMinute = *patch->addressConnectionsPerMinute;
    if (patch->addressSessionsPerMinute.has()) out->addressSessionsPerMinute = *patch->addressSessionsPerMinute;
    if (patch->addressWrongCodesPerMinute.has()) out->addressWrongCodesPerMinute = *patch->addressWrongCodesPerMinute;
    if (patch->addressRoomChangesPerMinute.has()) out->addressRoomChangesPerMinute = *patch->addressRoomChangesPerMinute;
    if (patch->idleRoomMs.has()) out->idleRoomMs = *patch->idleRoomMs;
    if (patch->idleMatchMs.has()) out->idleMatchMs = *patch->idleMatchMs;
    if (patch->maxMatchLogBytes.has()) out->maxMatchLogBytes = *patch->maxMatchLogBytes;
    if (patch->maxLogBytes.has()) out->maxLogBytes = *patch->maxLogBytes;
    if (patch->startDelayMs.has()) out->startDelayMs = *patch->startDelayMs;
    if (patch->addressOneTeam.has()) out->addressOneTeam = *patch->addressOneTeam;
    return out;
  }

  void onRequest(base::Ref<net::HttpRequest> req, base::Ref<net::HttpResponse> res) {
    const std::string path = base::split(req->url, "?")[0];
    if (path == "/healthz") {
      res->writeHead(draining ? 503 : 200, {{"content-type", "text/plain"}});
      res->end(draining ? "stopping\n" : "ok\n");
      return;
    }
    // The numbers behind /healthz are for this machine. A request a proxy passed on comes from this machine too, so one
    // that carries a proxy's header does not count.
    const bool local = isLoopback(req->remoteAddress) && !req->headers.has("x-forwarded-for") && !req->headers.has("forwarded");
    if (path == "/status" && (local || options->publicStatus.orElse(false))) {
      res->writeHead(200, {{"content-type", "application/json"}, {"cache-control", "no-store"}});
      res->end(status() + "\n");
      return;
    }
    if (base::startsWith(path, "/api/")) {
      // The account API is the accounts service's; a server without accounts still says so, as before.
      if (path == "/api/info" || path == "/api/session") {
        res->writeHead(200, {{"content-type", "application/json"}, {"cache-control", "no-store"}});
        res->end("{\"accounts\":false,\"signedIn\":false}");
      } else {
        res->writeHead(404, {{"content-type", "application/json"}, {"cache-control", "no-store"}});
        res->end("{\"error\":\"notFound\"}");
      }
      return;
    }
    res->writeHead(404, {{"content-type", "text/plain"}});
    res->end("Cyberlane match server. WebSocket at /ws\n");
  }

  void onUpgrade(base::Ref<net::HttpRequest> req, base::Ref<net::Upgrade> up) {
    const std::string path = base::split(req->url, "?")[0];
    if (path != "/ws") {
      up->destroy();
      return;
    }
    // A browser names the page that opens the socket. A page from elsewhere is refused; a client that is not a
    // browser (a bot, a test) sends no Origin and is let through: it could send any header it likes anyway, and it
    // holds no cookie of anybody.
    const base::Opt<std::string> origin = req->headers.get("origin");
    if (allowedOrigins.has() && origin.has() && !allowedOrigins->includes(*origin)) {
      up->refuse(403);
      return;
    }
    if (leaving || conns.size() >= limits->maxConnections) {
      up->refuse(503);
      return;
    }
    const bool trustProxy = options->trustProxy.orElse(false);
    if (!trustProxy && !saidProxy && req->headers.has("x-forwarded-for")) {
      saidProxy = true;
      log("requests come through a proxy (X-Forwarded-For), but --trust-proxy is not set: its players all count as one address");
    }
    const base::Ref<Caller> caller = callers.of(callerAddress(req, trustProxy));
    if ((limits->maxAddressConnections > 0 && caller->connections >= limits->maxAddressConnections) || !caller->newConnections.take()) {
      if (caller->refusalLines.take()) abuse(base::cat("too many connections from ", caller->address, ": refusing more"));
      up->refuse(429);
      return;
    }
    const auto self = base::self(this);
    up->accept([self, caller](base::Ref<net::WebSocket> ws) { self->onConnection(ws, caller); },
               base::make<net::WebSocketOptions>({.maxPayload = limits->maxFrameBytes}));
  }

  void onConnection(base::Ref<net::WebSocket> ws, base::Ref<Caller> caller) {
    const auto self = base::self(this);
    const base::Ref<Connection> conn = base::make<Connection>({
        .ws = ws,
        .caller = caller,
        .session = base::none,
        .tokens = limits->messageBurst,
        .refilledAt = base::nowMs(),
        .bytes = base::create<Bucket>(limits->bytesPerSecond * 60, limits->bytesBurst),
        .drops = 0,
        .lastErrorAt = -1e9,
        .alive = true,
        .openedAt = base::nowMs(),
        .closingAt = 0,
    });
    conns.add(conn);
    caller->connections++;
    ws->onMessage([self, conn](std::string data, bool isBinary) {
      try {
        self->onFrame(conn, data, isBinary);
      } catch (const std::exception& err) {
        self->abuse(base::cat("internal error while handling a message from ", conn->caller->address, ": ", err.what()));
        self->sendError(conn, protocol::ErrorCode::internal, "the server could not handle this message");
      }
    });
    ws->onPong([conn] { conn->alive = true; });
    ws->onError([](std::string /*message*/) {
      // 'close' follows; frames above maxPayload end up here too.
    });
    ws->onClose([self, conn](double /*code*/, std::string /*reason*/) { self->onClose(conn); });
  }

  void send(base::Ref<Connection> conn, protocol::ServerMessage msg) {
    deliver(conn->ws, base::toJson(msg).stringify());  // encodeMessage: one JSON text per frame
  }

  /**
   * Every accepted frame gets at most one reply, so replies are bounded by the message rate. Frames dropped by the
   * rate limit get a "rateLimited" error at most every 100 ms, so that a flood does not turn into a flood of replies.
   */
  void sendError(base::Ref<Connection> conn, protocol::ErrorCode code, std::string detail, base::Opt<double> n = base::none, bool dropped = false) {
    if (dropped) {
      const double now = base::nowMs();
      if (now - conn->lastErrorAt < 100) return;
      conn->lastErrorAt = now;
    }
    send(conn, base::make<protocol::ServerMessageError>({.code = code, .n = n, .detail = detail}));
  }

  bool takeToken(base::Ref<Connection> conn) {
    const double now = base::nowMs();
    conn->tokens = base::min(limits->messageBurst, conn->tokens + ((now - conn->refilledAt) / 1000) * limits->messagesPerSecond);
    conn->refilledAt = now;
    if (conn->tokens < 1) return false;
    conn->tokens -= 1;
    return true;
  }

  /**
   * Whether the connection and its address may send as much as this message has, before anything reads it. If not, the
   * client is told, with the number of the command it was: a purchase waits for the answer to its command.
   */
  bool takeBytes(base::Ref<Connection> conn, const std::string& data) {
    const double bytes = static_cast<double>(data.size());
    if (conn->bytes->has(bytes) && conn->caller->bytesAtOnce.has(bytes) && conn->caller->bytes.take(bytes)) {
      conn->caller->bytesAtOnce.take(bytes);
      conn->bytes->take(bytes);
      return true;
    }
    if (conn->caller->refusalLines.take()) abuse(base::cat("too much data from ", conn->caller->address, ": refusing some of its messages"));
    // As the game writes a command; from anything else the number is missing in the answer, as when the rate is exceeded.
    static thread_local const base::RegExp command("^\\{\"t\":\"cmd\",\"n\":([0-9]{1,15}),");
    const auto number = command.exec(data.substr(0, 64));
    sendError(conn, protocol::ErrorCode::rateLimited, "too much data in a short time; wait a moment",
              number.has() ? base::Opt<double>(base::toNumber(*(*number)[1])) : base::none);
    return false;
  }

  /** Whether the address may change rooms once more; if not, the client is told. */
  bool mayChange(base::Ref<Connection> conn, double cost = 1) {
    if (conn->caller->roomChanges.take(cost)) return true;
    sendError(conn, protocol::ErrorCode::rateLimited, "too many changes from your address; wait a moment");
    return false;
  }

  void onFrame(base::Ref<Connection> conn, std::string data, bool isBinary) {
    // A connection that is being closed is not listened to any more, however much it still sends.
    if (conn->ws->readyState() != net::WebSocket::OPEN) return;
    if (!takeToken(conn)) {
      conn->drops++;
      if (conn->drops > limits->maxDrops) {
        abuse(base::cat("closing a connection from ", conn->caller->address, " that keeps exceeding the message rate"));
        conn->ws->close(1008, "rate limit");
        return;
      }
      sendError(conn, protocol::ErrorCode::rateLimited, "too many messages", base::none, true);
      return;
    }
    if (isBinary) {
      sendError(conn, protocol::ErrorCode::binary, "only text frames are accepted");
      return;
    }
    // Only a command carrying a build may be larger than the usual limit; parseClientMessage checks which it is.
    // `data` is the frame's UTF-8: its size is the byte length, base::length the length in UTF-16 units.
    const double bytes = static_cast<double>(data.size());
    if (bytes > protocol::MAX_BUILD_MESSAGE_BYTES) {
      sendError(conn, protocol::ErrorCode::tooLarge, base::cat("messages are limited to ", protocol::MAX_CLIENT_MESSAGE_BYTES, " bytes"));
      return;
    }
    if (bytes > protocol::MAX_CLIENT_MESSAGE_BYTES && base::length(data) <= protocol::MAX_CLIENT_MESSAGE_BYTES) {
      // Multi-byte text that is small in characters but large in bytes is held to the small limit as well.
      sendError(conn, protocol::ErrorCode::tooLarge, base::cat("messages are limited to ", protocol::MAX_CLIENT_MESSAGE_BYTES, " bytes"));
      return;
    }
    if (!takeBytes(conn, data)) return;
    const auto parsed = protocol::parseClientMessage(data);
    if (!parsed.ok) {
      sendError(conn, *parsed.code, *parsed.detail);
      return;
    }
    dispatch(conn, *parsed.value);
  }

  void dispatch(base::Ref<Connection> conn, protocol::ClientMessage msg) {
    if (const auto hello = msg.tryAs<protocol::ClientMessageHello>()) {
      this->hello(conn, *hello);
      return;
    }
    if (!conn->session) {
      sendError(conn, protocol::ErrorCode::helloFirst, "send hello first");
      return;
    }
    const base::Ref<Session> s = *conn->session;
    if (s->room && !msg.is<protocol::ClientMessagePing>()) (*s->room)->activeAt = base::nowMs();
    switch (CL_GET(msg, t)) {
      case protocol::ClientMessageTag::hello:
        return;
      case protocol::ClientMessageTag::ping: {
        const auto ping = msg.as<protocol::ClientMessagePing>();
        double tick = 0;
        if (s->room && (*s->room)->match) tick = (*(*s->room)->match)->world->tick;
        send(conn, base::make<protocol::ServerMessagePong>({.c = ping->c, .tick = tick}));
        return;
      }
      case protocol::ClientMessageTag::queue:
      case protocol::ClientMessageTag::unqueue:
      case protocol::ClientMessageTag::party:
        return sendError(conn, protocol::ErrorCode::accountRequired, "this server has no accounts");
      case protocol::ClientMessageTag::create: {
        const auto create = msg.as<protocol::ClientMessageCreate>();
        if (!catalog->mode(create->mode).has()) return sendError(conn, protocol::ErrorCode::unknownMode, "no such mode");
        if (!catalog->has(create->mode, create->map)) return sendError(conn, protocol::ErrorCode::unknownMap, "this mode is not played on that map");
        if (draining) return sendError(conn, protocol::ErrorCode::serverFull, "the server is about to restart");
        if (roomsByCode.size() >= (singleRoom() ? 1 : limits->maxRooms))
          return sendError(conn, protocol::ErrorCode::serverFull, "no room for another room");
        const std::string address = conn->caller->address;
        const double own = roomsByCode.values().toArray().filter([&](base::Ref<Room> r) { return r->openedFrom == address; }).length();
        if (limits->maxAddressRooms > 0 && own >= limits->maxAddressRooms)
          return sendError(conn, protocol::ErrorCode::serverFull, "too many rooms from your address are open");
        if (!mayChange(conn, CREATE_COST)) return;
        leaveRoom(s);
        const base::Ref<Room> room = base::create<Room>(newRoomCode(), services, create->mode, create->map);
        room->openedFrom = address;
        if (create->bots.has()) room->bots = *create->bots;
        if (create->automation.has()) room->automation = *create->automation;
        roomsByCode.set(room->code, room);
        room->add(s);
        // The log says what happened, not who did it: no names, no addresses.
        log(base::cat("room ", room->code, ": created by ", s->account ? "an account" : "a guest", " (", create->mode, " on ", create->map, ")"));
        if (singleRoom()) {
          // Whoever connected before the host had opened the room sits down now.
          for (const auto& c : conns.values().toArray()) {
            if (c->session && !(*c->session)->room) joinOnlyRoom(c, *c->session);
          }
        }
        return;
      }
      case protocol::ClientMessageTag::join: {
        const auto join = msg.as<protocol::ClientMessageJoin>();
        // Codes are short: whoever tries them out is stopped before a guess that would fit is answered.
        if (!conn->caller->wrongCodes.has())
          return sendError(conn, protocol::ErrorCode::rateLimited, "too many wrong room codes from your address; wait a minute");
        const base::Opt<base::Ref<Room>> found = roomsByCode.get(join->code);
        // A room made by the matchmaker admits only the players it seated; to anybody else it does not exist.
        if (!found.has() || (*found)->kind == RoomKind::queue) {
          conn->caller->wrongCodes.take();
          if (!conn->caller->wrongCodes.has() && conn->caller->refusalLines.take())
            abuse(base::cat("too many wrong room codes from ", conn->caller->address, ": refusing more"));
          return sendError(conn, protocol::ErrorCode::unknownRoom, "no room with this code");
        }
        const base::Ref<Room> room = *found;
        if (s->room && *s->room == room) {
          s->send(base::make<protocol::ServerMessageRoom>({.room = room->info(s)}));
          return;
        }
        if (room->full()) return sendError(conn, protocol::ErrorCode::roomFull, "the room is full");
        if (!mayChange(conn)) return;
        leaveRoom(s);
        room->add(s);
        return;
      }
      case protocol::ClientMessageTag::leave:
        leaveRoom(s);
        s->send(base::make<protocol::ServerMessageLobby>({}));
        return;
      case protocol::ClientMessageTag::config: {
        const auto config = msg.as<protocol::ClientMessageConfig>();
        if (!mayChange(conn)) return;
        if (!s->room) return sendError(conn, protocol::ErrorCode::notInRoom, "join a room first");
        const auto err = (*s->room)->configure(s, config->mode, config->map, config->bots, config->automation);
        if (err.has()) sendError(conn, *err, "cannot change the room now");
        return;
      }
      case protocol::ClientMessageTag::seat: {
        const auto seat = msg.as<protocol::ClientMessageSeat>();
        if (!mayChange(conn)) return;
        if (!s->room) return sendError(conn, protocol::ErrorCode::notInRoom, "join a room first");
        const auto err = (*s->room)->takeSeat(s, seat->seat);
        if (!err.has()) return;
        const bool exists = seat->seat.has() && (*s->room)->seats.get(*seat->seat).has();
        sendError(conn, *err,
                  *err == protocol::ErrorCode::badSeat && exists ? "On this server players of one address do not play against each other with others."
                                                                 : "cannot take this seat");
        return;
      }
      case protocol::ClientMessageTag::figure: {
        const auto figure = msg.as<protocol::ClientMessageFigure>();
        if (!mayChange(conn)) return;
        // Outside a room the choice is kept on the session and goes along into the next room. A queue match
        // starts the moment it is made, so this is how a player picks the Operative for it: before searching.
        if (!s->room) {
          s->figure = figure->figure;
          return;
        }
        const auto err = (*s->room)->chooseFigure(s, figure->figure);
        if (err.has()) sendError(conn, *err, "cannot change the Operative now");
        return;
      }
      case protocol::ClientMessageTag::script: {
        const auto script = msg.as<protocol::ClientMessageScript>();
        if (!mayChange(conn)) return;
        // Like the figure: outside a room the claim is kept on the session and goes along into the next room (a
        // queue match starts the moment it is made). The room shows it only while it stays within its level.
        if (!s->room) {
          s->script = script->script;
          return;
        }
        const auto err = (*s->room)->claimScript(s, script->script);
        if (err.has()) {
          sendError(conn, *err,
                    *err == protocol::ErrorCode::scriptLevel ? "this room's automation level does not permit that package"
                                                             : "cannot change the script now");
        }
        return;
      }
      case protocol::ClientMessageTag::start: {
        if (!s->room) return sendError(conn, protocol::ErrorCode::notInRoom, "join a room first");
        if (!mayChange(conn, START_COST)) return;
        const auto err = (*s->room)->start(s);
        if (err.has()) sendError(conn, *err, whyNoStart(*s->room, *err));
        return;
      }
      case protocol::ClientMessageTag::loading:
      case protocol::ClientMessageTag::ready: {
        if (!s->room) return sendError(conn, protocol::ErrorCode::notInRoom, "join a room first");
        base::Null<double> progress = base::none;
        if (const auto loading = msg.tryAs<protocol::ClientMessageLoading>()) progress = (*loading)->progress;
        const auto err = (*s->room)->loaded(s, progress);
        if (err.has()) sendError(conn, *err, "no match is loading");
        return;
      }
      case protocol::ClientMessageTag::cmd: {
        const auto cmd = msg.as<protocol::ClientMessageCmd>();
        if (!s->room) return sendError(conn, protocol::ErrorCode::notInRoom, "join a room first", cmd->n);
        const base::Ref<Room> room = *s->room;
        if (!room->match) return sendError(conn, protocol::ErrorCode::notRunning, "no match is running", cmd->n);
        const auto seat = room->seatOf(s);
        if (!seat.has()) return sendError(conn, protocol::ErrorCode::notSeated, "you have no seat in this match", cmd->n);
        const SubmitResult r = (*room->match)->submit(*seat, base::toJson(cmd->cmd));
        if (const auto ok = r.tryAs<SubmitResultTrue>()) {
          room->ordered(*seat, cmd->cmd);
          send(conn, base::make<protocol::ServerMessageAck>({.n = cmd->n, .w = (*ok)->window, .q = (*ok)->seq}));
        } else {
          sendError(conn, *base::enumFrom<protocol::ErrorCode>(base::str(r.as<SubmitResultFalse>()->code)), "command refused", cmd->n);
        }
        return;
      }
    }
  }

  void welcome(base::Ref<Connection> conn, base::Ref<Session> s) {
    send(conn, base::make<protocol::ServerMessageWelcome>(
                   {.v = protocol::PROTOCOL_VERSION, .token = s->token, .name = s->name, .modes = catalog->modeInfos()}));
  }

  void hello(base::Ref<Connection> conn, base::Ref<protocol::ClientMessageHello> msg) {
    if (msg->v != protocol::PROTOCOL_VERSION) {
      sendError(conn, protocol::ErrorCode::version, base::cat("this server speaks protocol ", protocol::PROTOCOL_VERSION));
      return;
    }
    // What the client says its name is. It counts for a guest only; an account's name is the one the server holds.
    const std::string claimed = protocol::sanitizeName(msg->name, protocol::MAX_NAME_LENGTH, "Player");
    // A ticket proves an account. This server has no accounts service to ask.
    if (msg->ticket.has()) {
      sendError(conn, protocol::ErrorCode::accountRequired, "this ticket is not valid (any more)");
      return;
    }
    if (conn->session) {
      // A second hello on the same connection renames a guest; it cannot switch to another session.
      const base::Ref<Session> s = *conn->session;
      if (msg->token.has() && *msg->token != s->token) {
        sendError(conn, protocol::ErrorCode::badMessage, "this connection already belongs to a session");
        return;
      }
      if (!mayChange(conn)) return;
      if (!s->account) rename(s, claimed);
      welcome(conn, s);
      if (s->room) (*s->room)->broadcast();
      return;
    }
    base::Opt<base::Ref<Session>> known = base::none;
    if (msg->token.has() && !msg->token->empty()) known = sessionsByToken.get(*msg->token);
    base::Ref<Session> s;
    if (known.has()) {
      s = *known;
      // Reconnect: the session moves to this connection; an older connection of it is closed.
      const base::Null<base::Ref<net::WebSocket>> old = s->socket;
      if (old && *old != conn->ws) {
        for (const auto& c : conns.values().toArray()) {
          if (c->ws == *old) c->session = base::none;
        }
        (*old)->close(4000, "replaced by a new connection");
      }
      if (s->graceTimer) net::clearTimeout(*s->graceTimer);
      s->graceTimer = base::none;
      if (!s->account) rename(s, claimed);
    } else {
      if (draining) {
        sendError(conn, protocol::ErrorCode::serverFull, "the server is about to restart");
        return;
      }
      if (!conn->caller->newSessions.take()) {
        sendError(conn, protocol::ErrorCode::rateLimited, "too many new players from your address; wait a minute");
        return;
      }
      if (sessionsByToken.size() >= limits->maxConnections * 2) {
        sendError(conn, protocol::ErrorCode::serverFull, "too many sessions");
        return;
      }
      s = base::create<Session>(randomToken(18), claimed);
      sessionsByToken.set(s->token, s);
    }
    s->socket = conn->ws;
    s->address = conn->caller->address;
    conn->session = s;
    // The welcome goes out before anything about a room.
    welcome(conn, s);
    if (s->room) {
      const base::Ref<Room> room = *s->room;
      room->broadcast();
      room->resume(s);
    } else if (singleRoom()) {
      joinOnlyRoom(conn, s);
    }
  }

  void rename(base::Ref<Session> s, std::string name) {
    if (s->room)
      (*s->room)->rename(s, name);
    else
      s->name = name;
  }

  /** Removes a session for good: out of its room and forgotten. */
  void dropSession(base::Ref<Session> s) {
    if (s->graceTimer) net::clearTimeout(*s->graceTimer);
    s->graceTimer = base::none;
    for (const auto& c : conns.values().toArray()) {
      if (c->session && *c->session == s) c->session = base::none;
    }
    leaveRoom(s);
    s->socket = base::none;
    sessionsByToken.del(s->token);
  }

  void leaveRoom(base::Ref<Session> s) {
    if (!s->room) return;
    const base::Ref<Room> room = *s->room;
    room->remove(s);
    if (room->members.length() == 0) closeRoom(room);
  }

  void closeRoom(base::Ref<Room> room) {
    roomsByCode.del(room->code);
    room->close();
    log(base::cat("room ", room->code, ": closed"));
  }

  void onClose(base::Ref<Connection> conn) {
    if (conns.del(conn)) conn->caller->connections--;
    const base::Null<base::Ref<Session>> held = conn->session;
    conn->session = base::none;
    if (closed || !held) return;
    const base::Ref<Session> s = *held;
    if (!s->socket || *s->socket != conn->ws) return;
    s->socket = base::none;
    s->encoder->reset();
    // The seat in a room waits for the reconnect; without a room there is nothing to keep but the name.
    if (s->room) (*s->room)->broadcast();
    const auto self = base::self(this);
    s->graceTimer = net::setTimeout(
        [self, s] {
          s->graceTimer = base::none;
          if (s->socket) return;
          self->dropSession(s);
        },
        s->room ? limits->reconnectGraceMs : limits->lobbyGraceMs);
    // A pending reconnect window never keeps the process alive on its own.
    (*s->graceTimer)->unref();
  }

  std::string newRoomCode() {
    for (;;) {
      std::string code;
      for (double i = 0; i < protocol::ROOM_CODE_LENGTH; i++)
        code += base::charAt(protocol::ROOM_CODE_ALPHABET, randomInt(0, base::length(protocol::ROOM_CODE_ALPHABET)));
      if (!roomsByCode.has(code)) return code;
    }
  }

  /** Tells everybody in a room something no message of theirs asked for: the client shows the text. */
  void tell(base::Array<base::Ref<Session>> members, protocol::ErrorCode code, std::string detail) {
    for (const auto& m : members) m->send(base::make<protocol::ServerMessageError>({.code = code, .detail = detail}));
  }

  /** Drops what only takes up room: connections that say nothing or do not go, rooms and matches nobody uses. */
  void sweep() {
    const double now = base::nowMs();
    for (const auto& conn : conns.values().toArray()) {
      if (conn->ws->readyState() != net::WebSocket::OPEN) {
        if (conn->closingAt == 0)
          conn->closingAt = now;
        else if (now - conn->closingAt > CLOSE_GRACE_MS)
          conn->ws->terminate();
      } else if (!conn->session && limits->helloMs > 0 && now - conn->openedAt > limits->helloMs) {
        conn->ws->close(net::CLOSE_POLICY, "no hello");
      }
    }
    for (const auto& room : roomsByCode.values().toArray()) {
      const double idle = now - room->activeAt;
      const auto members = room->members.slice();
      if (room->match) {
        if (limits->idleMatchMs <= 0 || idle <= limits->idleMatchMs) continue;
        log(base::cat("room ", room->code, ": nobody has played for a while, ending the match"));
        const base::Ref<LiveMatch> match = *room->match;
        match->stop();
        tell(members, protocol::ErrorCode::notRunning, "The match was ended: nobody had played for a while.");
      } else if (limits->idleRoomMs > 0 && idle > limits->idleRoomMs) {
        log(base::cat("room ", room->code, ": nobody has done anything for a while"));
        closeRoom(room);
        tell(members, protocol::ErrorCode::notInRoom, "The room was closed: nobody had done anything for a while.");
      }
    }
    callers.forgetIdle();
  }

  /** One line per heartbeat at most, while the machine is too slow for its matches. */
  void sayLate() {
    double resets = lateResets;
    for (const auto& room : roomsByCode.values())
      if (room->match) resets += (*room->match)->stats->lateResets;
    if (resets > lateResetsSaid)
      log(base::cat("too slow for the matches running: they stood still ", resets - lateResetsSaid, " times since the last look, with ",
                    seatsInPlay(), " seats in play (--max-seats)"));
    lateResetsSaid = resets;
  }

  void beat() {
    sayLate();
    for (const auto& conn : conns.values().toArray()) {
      if (!conn->alive) {
        conn->ws->terminate();
        continue;
      }
      conn->alive = false;
      conn->ws->ping();
    }
  }
};

}  // namespace

base::Ref<Limits> DEFAULT_LIMITS() {
  static thread_local const base::Ref<Limits> value = base::make<Limits>({
      .maxConnections = 256,
      .maxRooms = 64,
      .maxMembersPerRoom = 16,
      .messagesPerSecond = 40,
      .messageBurst = 80,
      .maxDrops = 400,
      .maxFrameBytes = 56 * 1024,
      .bytesPerSecond = 24 * 1024,
      .bytesBurst = 128 * 1024,
      .addressBytesPerSecond = 64 * 1024,
      .addressBytesBurst = 192 * 1024,
      .addressBytesAtOnce = 56 * 1024,
      .reconnectGraceMs = 60000,
      .heartbeatMs = 20000,
      .lobbyGraceMs = 5000,
      .helloMs = 10000,
      .maxSeats = 32,
      .maxAddressConnections = 16,
      .maxAddressRooms = 8,
      .maxAddressSeats = 16,
      .addressConnectionsPerMinute = 120,
      .addressSessionsPerMinute = 30,
      .addressWrongCodesPerMinute = 10,
      .addressRoomChangesPerMinute = 1200,
      .idleRoomMs = 0,
      .idleMatchMs = 0,
      .maxMatchLogBytes = 16.0 * 1024 * 1024,
      .maxLogBytes = 1024.0 * 1024 * 1024,
      .startDelayMs = 0,
      .addressOneTeam = false,
  });
  return value;
}

base::Ref<RunningServer> startServer(base::Opt<base::Ref<ServerOptions>> options) {
  const auto server = base::create<StartServerObject>(options.has() ? *options : base::make<ServerOptions>({}));
  server->open();
  return server;
}

}  // namespace cl::server
