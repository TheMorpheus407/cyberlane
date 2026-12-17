// The match server: HTTP (static client files, health), WebSocket connections, sessions, rooms.
// Every client frame is size-checked, rate-limited and validated before anything acts on it; whatever a client
// sends, the worst it gets back is an error message or a closed connection.
import { randomBytes, randomInt } from "node:crypto";
import type { IncomingMessage, Server as HttpServer, ServerResponse } from "node:http";
import { createServer } from "node:http";
import type { Duplex } from "node:stream";
import type { ClientMessage, ErrorCode, ServerMessage } from "@cyberlane/protocol";
import {
  encodeMessage,
  MAX_BUILD_MESSAGE_BYTES,
  MAX_CLIENT_MESSAGE_BYTES,
  MAX_NAME_LENGTH,
  parseClientMessage,
  PROTOCOL_VERSION,
  ROOM_CODE_ALPHABET,
  ROOM_CODE_LENGTH,
  sanitizeName,
} from "@cyberlane/protocol";
import type { AccountsOptions } from "@cyberlane/accounts";
import { AccountService } from "@cyberlane/accounts";
import type { RawData, WebSocket } from "ws";
import { WebSocketServer } from "ws";
import { createApi } from "./api.ts";
import { ContentCatalog } from "./catalog.ts";
import type { LoadingTimes } from "./loading.ts";
import { DEFAULT_LOADING } from "./loading.ts";
import type { LiveMatch, MatchClock } from "./match.ts";
import type { QueueOptions } from "./queue.ts";
import { QueueManager } from "./queue.ts";
import { Room } from "./room.ts";
import { Session } from "./session.ts";
import { serveStatic } from "./static.ts";

export interface Limits {
  maxConnections: number;
  maxRooms: number;
  maxMembersPerRoom: number;
  /** Token bucket per connection: sustained messages per second and burst size. */
  messagesPerSecond: number;
  messageBurst: number;
  /** Dropped messages (rate limit) after which the connection is closed. */
  maxDrops: number;
  /** Hard frame limit enforced by the WebSocket layer (the connection is closed above it). */
  maxFrameBytes: number;
  /** How long a session waits for a reconnect after its connection dropped. */
  reconnectGraceMs: number;
  heartbeatMs: number;
}

export const DEFAULT_LIMITS: Limits = {
  maxConnections: 256,
  maxRooms: 64,
  maxMembersPerRoom: 16,
  messagesPerSecond: 40,
  messageBurst: 80,
  maxDrops: 400,
  maxFrameBytes: 56 * 1024,
  reconnectGraceMs: 60_000,
  heartbeatMs: 20_000,
};

export interface ServerHooks {
  matchStart?(room: Room, match: LiveMatch): void;
  /** Called at every window boundary of every match, right after the views were sent. */
  boundary?(room: Room, match: LiveMatch): void;
  matchEnd?(room: Room, match: LiveMatch): void;
}

export interface ServerOptions {
  /** 0 picks a free port. */
  port?: number;
  /** Interface to bind; the default keeps the server local. */
  host?: string;
  /** Clock speed of matches; 1 is real time. */
  speed?: number;
  /** The matches' clock (tests move it themselves); real time if absent. */
  clock?: MatchClock;
  /** How long a match waits for its players to load, and the countdown after (default DEFAULT_LOADING). */
  loading?: Partial<LoadingTimes>;
  /** Directory for command logs, or null for none. */
  logDir?: string | null;
  /** Built client to serve over HTTP, or null. */
  staticDir?: string | null;
  contentDir?: string;
  limits?: Partial<Limits>;
  hooks?: ServerHooks;
  /** Fixed seed for every match (tests); random otherwise. */
  seed?: number;
  log?: (line: string) => void;
  /**
   * Accounts, ratings and queues (packages/accounts). Without this the server is what it was before: guests and
   * rooms for free play. With it the account interface is served under /api/, a connection can prove an account
   * with a ticket, and the WebSocket accepts browsers from `accounts.origins` only.
   */
  accounts?: AccountsOptions;
  queue?: Partial<QueueOptions>;
  /** The server is behind a reverse proxy of the operator: take the caller's address from X-Forwarded-For. */
  trustProxy?: boolean;
  /**
   * Web origins whose pages may open the WebSocket (browsers always send an Origin header). Defaults to
   * `accounts.origins`; without accounts and without this, any origin is accepted, as before.
   */
  allowedOrigins?: string[];
}

export interface RunningServer {
  port: number;
  host: string;
  /** ws://host:port/ws */
  wsUrl: string;
  httpUrl: string;
  rooms(): Room[];
  sessions(): number;
  connections(): number;
  /** The account service and the queues, or null on a server without accounts. */
  accounts: AccountService | null;
  /** Runs the periodic sweep now (the server runs it every minute): expired sessions, deleted accounts, old history. */
  housekeeping(): void;
  queue: QueueManager | null;
  close(): Promise<void>;
}

/** Per-connection state: the rate limiter and the session once the client said hello. */
interface Connection {
  ws: WebSocket;
  session: Session | null;
  tokens: number;
  refilledAt: number;
  drops: number;
  lastErrorAt: number;
  alive: boolean;
}

export async function startServer(options: ServerOptions = {}): Promise<RunningServer> {
  const limits: Limits = { ...DEFAULT_LIMITS, ...options.limits };
  const host = options.host ?? "127.0.0.1";
  const log = options.log ?? ((line: string) => console.log(line));
  const catalog = new ContentCatalog(options.contentDir);
  const hooks = options.hooks ?? {};
  const rooms = new Map<string, Room>();
  const sessions = new Map<string, Session>();
  const connections = new Set<Connection>();
  /** The one live session of each signed-in account. */
  const accountSessions = new Map<string, Session>();

  // Opening the database can fail (a newer schema, a bad origin): better here than after the port is taken.
  const accounts = options.accounts ? new AccountService(options.accounts) : null;
  const allowedOrigins = options.allowedOrigins ?? accounts?.cfg.origins ?? null;
  let queue: QueueManager | null = null;

  const services = {
    onQueueMatchEnd: (room: Room, match: LiveMatch) => queue?.matchEnded(room, match),
    catalog,
    speed: options.speed ?? 1,
    ...(options.clock ? { clock: options.clock } : {}),
    loading: { ...DEFAULT_LOADING, ...options.loading },
    logDir: options.logDir === undefined ? null : options.logDir,
    nextSeed: () => options.seed ?? randomInt(1, 2 ** 31 - 1),
    log,
    maxMembers: limits.maxMembersPerRoom,
    onMatchStart: hooks.matchStart,
    onBoundary: hooks.boundary,
    onMatchEnd: hooks.matchEnd,
  };

  if (accounts) {
    queue = new QueueManager(
      {
        service: accounts,
        catalog,
        createRoom: (modeId, mapId) => {
          if (rooms.size >= limits.maxRooms) return null;
          const room = new Room(newRoomCode(), services, modeId, mapId);
          rooms.set(room.code, room);
          return room;
        },
        sessionOfAccount: (id) => accountSessions.get(id) ?? null,
        log,
        now: () => accounts.now(),
      },
      options.queue,
    );
    queue.start();
  }

  /** Ends a connection for good because the account behind it is gone or was signed out. */
  function closeAccountSession(s: Session): void {
    const ws = s.socket;
    dropSession(s);
    ws?.close(4001, "signed out");
  }

  /**
   * The account session behind a connection ran out of time. The connection goes on as a guest's: it keeps its room
   * and its seat (a match is not thrown away because twelve hours passed), and loses everything that needs an
   * account: the name's standing as an account's, its party, its search. With `tell` the client gets a welcome
   * that says so.
   */
  function downgradeToGuest(s: Session, tell: boolean): void {
    if (!s.account) return;
    if (accountSessions.get(s.account.id) === s) accountSessions.delete(s.account.id);
    s.account = null;
    queue?.sessionGone(s);
    if (tell) s.send({ t: "welcome", v: PROTOCOL_VERSION, token: s.token, name: s.name, modes: catalog.modeInfos() });
    s.room?.broadcast();
  }

  /**
   * Called before a session's message is acted on: a connection is an account's only while the account session it
   * was opened with is alive. Returns the session, now possibly a guest's.
   */
  function checkAccount(s: Session, tell: boolean, thorough = false): void {
    if (!s.account) return;
    // Every message: is the account session alive (a map lookup). Every hello, in addition: does the account still
    // exist (a database read; the operator's command can delete it while the server runs).
    const ok = thorough ? accounts?.accountUsable(s.account.sessionRef) : accounts?.sessionAlive(s.account.sessionRef);
    if (!ok) downgradeToGuest(s, tell);
  }

  if (accounts) {
    // Every account session that ends reaches the connections opened with it, whatever ended it. Expiry turns the
    // connection into a guest's; a sign-out, a removed passkey, a deleted account or an eviction closes it.
    accounts.onSessionEnded = (ref, reason) => {
      for (const s of Array.from(sessions.values())) {
        if (s.account?.sessionRef !== ref) continue;
        if (reason === "expired") downgradeToGuest(s, true);
        else closeAccountSession(s);
      }
    };
  }

  /**
   * The periodic sweep. The account service drops what has expired (which reaches the connections through the
   * callback above); then every connected account is looked at once more: one whose account no longer exists
   * (deleted by the operator's command) is closed, one whose session is gone without notice is made a guest.
   */
  function runHousekeeping(): void {
    if (!accounts) return;
    const pruned = accounts.housekeeping();
    if (pruned.matches > 0 || pruned.accounts > 0) log(`accounts: housekeeping removed ${pruned.matches} old match record(s) and ${pruned.accounts} inactive account(s)`);
    for (const s of Array.from(sessions.values())) {
      if (!s.account) continue;
      if (!accounts.accountExists(s.account.id)) closeAccountSession(s);
      else checkAccount(s, true);
    }
  }

  const api = accounts
    ? createApi({
        service: accounts,
        queueInfos: () => queue?.queueInfos() ?? [],
        renamed: (accountId, name) => {
          const s = accountSessions.get(accountId);
          if (!s) return;
          s.name = name;
          s.room?.broadcast();
        },
        trustProxy: options.trustProxy === true,
        log,
      })
    : null;

  const housekeeping = accounts
    ? setInterval(() => {
        try {
          runHousekeeping();
        } catch (err) {
          log(`accounts: housekeeping failed: ${err instanceof Error ? err.message : String(err)}`);
        }
      }, 60_000)
    : null;
  housekeeping?.unref();

  const http: HttpServer = createServer((req: IncomingMessage, res: ServerResponse) => {
    try {
      const path = (req.url ?? "/").split("?")[0];
      if (path === "/healthz") {
        res.writeHead(200, { "content-type": "text/plain" }).end("ok\n");
        return;
      }
      if (path.startsWith("/api/")) {
        if (api) void api(req, res);
        else if (path === "/api/info" || path === "/api/session") res.writeHead(200, { "content-type": "application/json", "cache-control": "no-store" }).end('{"accounts":false,"signedIn":false}');
        else res.writeHead(404, { "content-type": "application/json", "cache-control": "no-store" }).end('{"error":"notFound"}');
        return;
      }
      if (options.staticDir && serveStatic(options.staticDir, req, res)) return;
      res.writeHead(404, { "content-type": "text/plain" }).end("Cyberlane match server. WebSocket at /ws\n");
    } catch {
      if (!res.headersSent) res.writeHead(500);
      res.end();
    }
  });

  const wss = new WebSocketServer({ noServer: true, maxPayload: limits.maxFrameBytes, perMessageDeflate: false });

  http.on("upgrade", (req: IncomingMessage, socket: Duplex, head: Buffer) => {
    const path = (req.url ?? "").split("?")[0];
    if (path !== "/ws") {
      socket.destroy();
      return;
    }
    // A browser names the page that opens the socket. A page from elsewhere is refused; a client that is not a
    // browser (a bot, a test) sends no Origin and is let through: it could send any header it likes anyway, and it
    // holds no cookie of anybody.
    const origin = req.headers.origin;
    if (allowedOrigins && typeof origin === "string" && !allowedOrigins.includes(origin)) {
      socket.end("HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\n");
      return;
    }
    if (connections.size >= limits.maxConnections) {
      socket.end("HTTP/1.1 503 Service Unavailable\r\nConnection: close\r\n\r\n");
      return;
    }
    wss.handleUpgrade(req, socket, head, (ws) => onConnection(ws));
  });

  function onConnection(ws: WebSocket): void {
    const conn: Connection = {
      ws,
      session: null,
      tokens: limits.messageBurst,
      refilledAt: performance.now(),
      drops: 0,
      lastErrorAt: -1e9,
      alive: true,
    };
    connections.add(conn);
    ws.on("message", (data: RawData, isBinary: boolean) => {
      try {
        onFrame(conn, data, isBinary);
      } catch (err) {
        log(`internal error while handling a message: ${err instanceof Error ? (err.stack ?? err.message) : String(err)}`);
        sendError(conn, "internal", "the server could not handle this message");
      }
    });
    ws.on("pong", () => {
      conn.alive = true;
    });
    ws.on("error", () => {
      // 'close' follows; frames above maxPayload end up here too.
    });
    ws.on("close", () => onClose(conn));
  }

  function send(conn: Connection, msg: ServerMessage): void {
    if (conn.ws.readyState === 1) conn.ws.send(encodeMessage(msg));
  }

  /**
   * Every accepted frame gets at most one reply, so replies are bounded by the message rate. Frames dropped by the
   * rate limit get a "rateLimited" error at most every 100 ms, so that a flood does not turn into a flood of replies.
   */
  function sendError(conn: Connection, code: ErrorCode, detail: string, n?: number, dropped = false): void {
    if (dropped) {
      const now = performance.now();
      if (now - conn.lastErrorAt < 100) return;
      conn.lastErrorAt = now;
    }
    send(conn, n === undefined ? { t: "error", code, detail } : { t: "error", code, n, detail });
  }

  function takeToken(conn: Connection): boolean {
    const now = performance.now();
    conn.tokens = Math.min(limits.messageBurst, conn.tokens + ((now - conn.refilledAt) / 1000) * limits.messagesPerSecond);
    conn.refilledAt = now;
    if (conn.tokens < 1) return false;
    conn.tokens -= 1;
    return true;
  }

  function onFrame(conn: Connection, data: RawData, isBinary: boolean): void {
    if (!takeToken(conn)) {
      conn.drops++;
      if (conn.drops > limits.maxDrops) {
        log("closing a connection that keeps exceeding the message rate");
        conn.ws.close(1008, "rate limit");
        return;
      }
      sendError(conn, "rateLimited", "too many messages", undefined, true);
      return;
    }
    if (isBinary) {
      sendError(conn, "binary", "only text frames are accepted");
      return;
    }
    const buf = Array.isArray(data) ? Buffer.concat(data) : Buffer.isBuffer(data) ? data : Buffer.from(data);
    // Only a command carrying a build may be larger than the usual limit; parseClientMessage checks which it is.
    if (buf.length > MAX_BUILD_MESSAGE_BYTES) {
      sendError(conn, "tooLarge", `messages are limited to ${MAX_CLIENT_MESSAGE_BYTES} bytes`);
      return;
    }
    const text = buf.toString("utf8");
    if (buf.length > MAX_CLIENT_MESSAGE_BYTES && text.length <= MAX_CLIENT_MESSAGE_BYTES) {
      // Multi-byte text that is small in characters but large in bytes is held to the small limit as well.
      sendError(conn, "tooLarge", `messages are limited to ${MAX_CLIENT_MESSAGE_BYTES} bytes`);
      return;
    }
    const parsed = parseClientMessage(text);
    if (!parsed.ok) {
      sendError(conn, parsed.code, parsed.detail);
      return;
    }
    dispatch(conn, parsed.value);
  }

  function dispatch(conn: Connection, msg: ClientMessage): void {
    if (msg.t === "hello") {
      hello(conn, msg);
      return;
    }
    const s = conn.session;
    if (!s) {
      sendError(conn, "helloFirst", "send hello first");
      return;
    }
    checkAccount(s, true);
    switch (msg.t) {
      case "ping":
        send(conn, { t: "pong", c: msg.c, tick: s.room?.match?.world.tick ?? 0 });
        return;
      case "queue": {
        if (!queue) return sendError(conn, "accountRequired", "this server has no accounts");
        const err = queue.enqueue(s, msg.mode);
        if (err) sendError(conn, err, "cannot enter the queue");
        return;
      }
      case "unqueue": {
        if (!queue) return sendError(conn, "accountRequired", "this server has no accounts");
        const err = queue.dequeue(s);
        if (err) sendError(conn, err, "not in a queue");
        return;
      }
      case "party": {
        if (!queue) return sendError(conn, "accountRequired", "this server has no accounts");
        const err = queue.party(s, msg.op, msg.op === "join" ? msg.code : undefined);
        if (err) sendError(conn, err, "cannot change the party");
        return;
      }
      case "create": {
        if (queue?.isQueued(s)) return sendError(conn, "inQueue", "leave the queue first");
        if (!catalog.mode(msg.mode)) return sendError(conn, "unknownMode", "no such mode");
        if (!catalog.has(msg.mode, msg.map)) return sendError(conn, "unknownMap", "this mode is not played on that map");
        if (rooms.size >= limits.maxRooms) return sendError(conn, "serverFull", "no room for another room");
        leaveRoom(s);
        const room = new Room(newRoomCode(), services, msg.mode, msg.map);
        if (msg.bots !== undefined) room.bots = msg.bots;
        if (msg.automation !== undefined) room.automation = msg.automation;
        rooms.set(room.code, room);
        room.add(s);
        // The log says what happened, not who did it: no names, no addresses.
        log(`room ${room.code}: created by ${s.account ? "an account" : "a guest"} (${msg.mode} on ${msg.map})`);
        return;
      }
      case "join": {
        if (queue?.isQueued(s)) return sendError(conn, "inQueue", "leave the queue first");
        const room = rooms.get(msg.code);
        // A room made by the matchmaker admits only the players it seated; to anybody else it does not exist.
        if (!room || (room.kind === "queue" && !queue?.mayJoin(room, s))) return sendError(conn, "unknownRoom", "no room with this code");
        if (s.room === room) {
          s.send({ t: "room", room: room.info(s) });
          return;
        }
        if (room.full) return sendError(conn, "roomFull", "the room is full");
        leaveRoom(s);
        room.add(s);
        return;
      }
      case "leave":
        leaveRoom(s);
        s.send({ t: "lobby" });
        return;
      case "config": {
        if (!s.room) return sendError(conn, "notInRoom", "join a room first");
        const err = s.room.configure(s, msg.mode, msg.map, msg.bots, msg.automation);
        if (err) sendError(conn, err, "cannot change the room now");
        return;
      }
      case "seat": {
        if (!s.room) return sendError(conn, "notInRoom", "join a room first");
        const err = s.room.takeSeat(s, msg.seat);
        if (err) sendError(conn, err, "cannot take this seat");
        return;
      }
      case "figure": {
        // Outside a room the choice is kept on the session and goes along into the next room. A queue match
        // starts the moment it is made, so this is how a player picks the Operative for it: before searching.
        if (!s.room) {
          s.figure = msg.figure;
          return;
        }
        const err = s.room.chooseFigure(s, msg.figure);
        if (err) sendError(conn, err, "cannot change the Operative now");
        return;
      }
      case "script": {
        // Like the figure: outside a room the claim is kept on the session and goes along into the next room (a
        // queue match starts the moment it is made). The room shows it only while it stays within its level.
        if (!s.room) {
          s.script = msg.script;
          return;
        }
        const err = s.room.claimScript(s, msg.script);
        if (err) sendError(conn, err, err === "scriptLevel" ? "this room's automation level does not permit that package" : "cannot change the script now");
        return;
      }
      case "start": {
        if (!s.room) return sendError(conn, "notInRoom", "join a room first");
        const err = s.room.start(s);
        if (err) sendError(conn, err, "cannot start the match");
        return;
      }
      case "loading":
      case "ready": {
        if (!s.room) return sendError(conn, "notInRoom", "join a room first");
        const err = s.room.loaded(s, msg.t === "ready" ? null : msg.progress);
        if (err) sendError(conn, err, "no match is loading");
        return;
      }
      case "cmd": {
        const room = s.room;
        if (!room) return sendError(conn, "notInRoom", "join a room first", msg.n);
        if (!room.match) return sendError(conn, "notRunning", "no match is running", msg.n);
        const seat = room.seatOf(s);
        if (seat === null) return sendError(conn, "notSeated", "you have no seat in this match", msg.n);
        const r = room.match.submit(seat, msg.cmd);
        if (r.ok) send(conn, { t: "ack", n: msg.n, w: r.window, q: r.seq });
        else sendError(conn, r.code, "command refused", msg.n);
        return;
      }
    }
  }

  function hello(conn: Connection, msg: Extract<ClientMessage, { t: "hello" }>): void {
    if (msg.v !== PROTOCOL_VERSION) {
      sendError(conn, "version", `this server speaks protocol ${PROTOCOL_VERSION}`);
      return;
    }
    // What the client says its name is. It counts for a guest only; an account's name is the one the server holds.
    const claimed = sanitizeName(msg.name, MAX_NAME_LENGTH, "Player");
    // A ticket proves an account. It is spent here whatever follows.
    let proven: { accountId: string; displayName: string; sessionRef: string } | null = null;
    if (msg.ticket !== undefined) {
      proven = accounts ? accounts.redeemTicket(msg.ticket) : null;
      if (!proven) {
        sendError(conn, accounts ? "badTicket" : "accountRequired", "this ticket is not valid (any more)");
        return;
      }
    }
    const welcome = (s: Session): void => {
      const w: Extract<ServerMessage, { t: "welcome" }> = { t: "welcome", v: PROTOCOL_VERSION, token: s.token, name: s.name, modes: catalog.modeInfos() };
      if (s.account) w.account = true;
      send(conn, w);
    };
    if (conn.session) {
      // A second hello on the same connection renames a guest or signs the connection in; it cannot switch to
      // another session or another account.
      const s = conn.session;
      // An account whose session has ended meanwhile is a guest from here on, unless a fresh ticket came along.
      if (!proven) checkAccount(s, false, true);
      if (msg.token !== undefined && msg.token !== s.token) {
        sendError(conn, "badMessage", "this connection already belongs to a session");
        return;
      }
      if (proven && s.account && s.account.id !== proven.accountId) {
        sendError(conn, "badMessage", "this connection already belongs to another account");
        return;
      }
      const older = proven ? bindAccount(s, proven) : null;
      if (!proven && !s.account) s.name = claimed;
      welcome(s);
      if (older) retire(older, s);
      s.room?.broadcast();
      if (proven) rejoinQueueRoom(s);
      return;
    }
    let s = msg.token ? sessions.get(msg.token) : undefined;
    // A session token resumes its own session only: it cannot carry a seat over to a different account.
    if (s && proven && s.account && s.account.id !== proven.accountId) s = undefined;
    if (s) {
      // Reconnect: the session moves to this connection; an older connection of it is closed.
      const old = s.socket;
      if (old && old !== conn.ws) {
        for (const c of connections) if (c.ws === old) c.session = null;
        old.close(4000, "replaced by a new connection");
      }
      if (s.graceTimer) clearTimeout(s.graceTimer);
      s.graceTimer = null;
      // A session token keeps a seat; it does not keep an account alive. If the account session behind this
      // connection has ended meanwhile and no fresh ticket came with the hello, the session goes on as a guest's.
      if (!proven) checkAccount(s, false, true);
      if (!s.account) s.name = claimed;
    } else {
      if (sessions.size >= limits.maxConnections * 2) {
        sendError(conn, "serverFull", "too many sessions");
        return;
      }
      s = new Session(randomBytes(18).toString("base64url"), claimed);
      sessions.set(s.token, s);
    }
    s.socket = conn.ws;
    conn.session = s;
    const older = proven ? bindAccount(s, proven) : null;
    // The welcome goes out before anything about a room.
    welcome(s);
    const room = s.room;
    if (room) {
      room.broadcast();
      room.resume(s);
    }
    if (older) retire(older, s);
    if (s.account && !s.room) rejoinQueueRoom(s);
  }

  /**
   * Ties a session to the account its ticket proved. An account has one live session: an older one (another tab,
   * a connection that hung) ends, and with it its place in a room, a party or a queue.
   */
  function bindAccount(s: Session, proven: { accountId: string; displayName: string; sessionRef: string }): Session | null {
    s.account = { id: proven.accountId, sessionRef: proven.sessionRef };
    s.name = proven.displayName;
    const old = accountSessions.get(proven.accountId);
    accountSessions.set(proven.accountId, s);
    return old && old !== s ? old : null;
  }

  /**
   * Ends the older session of an account in favour of `s`. The older session's place in a room passes to the new
   * one (a reload, a second tab, a connection that hung): the player keeps the seat and is not counted as having
   * left.
   */
  function retire(old: Session, s: Session): void {
    const room = old.room;
    if (room && !s.room) {
      room.handover(old, s);
      room.resume(s);
      room.broadcast();
    }
    const ws = old.socket;
    dropSession(old);
    ws?.close(4001, "signed in elsewhere");
  }

  /** A new connection of an account that is in a running queue match gets its seat back. */
  function rejoinQueueRoom(s: Session): void {
    if (!queue || !s.account || s.room) return;
    const room = queue.runningRoomOf(s.account.id);
    if (room && !room.full) room.add(s);
  }

  /** Removes a session for good: out of its room, its party and its queue, and forgotten. */
  function dropSession(s: Session): void {
    if (s.graceTimer) clearTimeout(s.graceTimer);
    s.graceTimer = null;
    for (const c of connections) if (c.session === s) c.session = null;
    queue?.sessionGone(s);
    leaveRoom(s);
    s.socket = null;
    sessions.delete(s.token);
    if (s.account && accountSessions.get(s.account.id) === s) accountSessions.delete(s.account.id);
  }

  function leaveRoom(s: Session): void {
    const room = s.room;
    if (!room) return;
    room.remove(s);
    if (room.members.length === 0) closeRoom(room);
  }

  function closeRoom(room: Room): void {
    rooms.delete(room.code);
    room.close();
    queue?.roomClosed(room);
    log(`room ${room.code}: closed`);
  }

  function onClose(conn: Connection): void {
    connections.delete(conn);
    const s = conn.session;
    conn.session = null;
    if (closed || !s || s.socket !== conn.ws) return;
    s.socket = null;
    s.encoder.reset();
    // A search and a party need a live connection; the seat in a room waits for the reconnect.
    queue?.sessionGone(s);
    s.room?.broadcast();
    s.graceTimer = setTimeout(() => {
      s.graceTimer = null;
      if (s.socket) return;
      dropSession(s);
    }, limits.reconnectGraceMs);
    // A pending reconnect window never keeps the process alive on its own.
    s.graceTimer.unref();
  }

  function newRoomCode(): string {
    for (;;) {
      let code = "";
      for (let i = 0; i < ROOM_CODE_LENGTH; i++) code += ROOM_CODE_ALPHABET[randomInt(ROOM_CODE_ALPHABET.length)];
      if (!rooms.has(code)) return code;
    }
  }

  const heartbeat = setInterval(() => {
    for (const conn of connections) {
      if (!conn.alive) {
        conn.ws.terminate();
        continue;
      }
      conn.alive = false;
      try {
        conn.ws.ping();
      } catch {
        // the close handler cleans up
      }
    }
  }, limits.heartbeatMs);
  heartbeat.unref();
  let closed = false;

  await new Promise<void>((resolve, reject) => {
    http.once("error", reject);
    http.listen(options.port ?? 0, host, () => {
      http.off("error", reject);
      resolve();
    });
  });
  const address = http.address();
  const port = typeof address === "object" && address ? address.port : (options.port ?? 0);
  const urlHost = host.includes(":") ? `[${host}]` : host;

  return {
    port,
    host,
    wsUrl: `ws://${urlHost}:${port}/ws`,
    httpUrl: `http://${urlHost}:${port}/`,
    rooms: () => Array.from(rooms.values()),
    sessions: () => sessions.size,
    connections: () => connections.size,
    accounts,
    housekeeping: runHousekeeping,
    queue,
    close: async () => {
      if (closed) return;
      closed = true;
      clearInterval(heartbeat);
      if (housekeeping) clearInterval(housekeeping);
      queue?.stop();
      // Running queue matches are aborted here and booked as aborted (no rating changes) before the database closes.
      for (const room of rooms.values()) room.close();
      rooms.clear();
      accountSessions.clear();
      for (const s of sessions.values()) if (s.graceTimer) clearTimeout(s.graceTimer);
      sessions.clear();
      for (const conn of connections) conn.ws.terminate();
      connections.clear();
      await new Promise<void>((resolve) => wss.close(() => resolve()));
      await new Promise<void>((resolve) => {
        http.close(() => resolve());
        http.closeAllConnections();
      });
      accounts?.close();
    },
  };
}
