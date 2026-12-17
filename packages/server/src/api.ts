// The account interface over HTTP: /api/* (shapes in packages/protocol/src/account.ts). Same origin only.
//
// What this layer enforces before the account service sees a request:
//   - Origin: every POST must carry an Origin header that is one of the configured origins; a GET that carries an
//     Origin or Sec-Fetch-Site header must be same-origin. No CORS headers are ever sent, so no other site can read
//     an answer either.
//   - POST bodies are JSON with a JSON content type (a plain HTML form cannot produce one) and at most 64 KiB.
//   - The session token travels only in a cookie (HttpOnly, SameSite=Strict, Secure and `__Host-` under https) and
//     never in an address, a body the page can read, or a log line. Nothing of a request is logged.
//   - Every answer is `no-store`.
//   - Attempts are counted per caller; the caller is a keyed hash of the address, held in memory only.
import type { IncomingMessage, ServerResponse } from "node:http";
import type { AccountService } from "@cyberlane/accounts";
import { AccountError, isRanked, sessionCookieName, sessionCookieSecure } from "@cyberlane/accounts";
import type { AccountApiError, QueueInfo } from "@cyberlane/protocol";

const MAX_BODY_BYTES = 64 * 1024;
const MODE_ID = /^[a-z0-9-]{1,24}$/;

export interface ApiDeps {
  service: AccountService;
  queueInfos(): QueueInfo[];
  /** An account changed its name: connections of the account show the new one. */
  renamed(accountId: string, name: string): void;
  /**
   * True if the server sits behind a reverse proxy the operator controls: the caller's address is then the last
   * entry of X-Forwarded-For (the one that proxy appended). False: the address of the TCP connection.
   */
  trustProxy: boolean;
  log(line: string): void;
}

function callerAddress(req: IncomingMessage, trustProxy: boolean): string {
  if (trustProxy) {
    const xff = req.headers["x-forwarded-for"];
    const list = (Array.isArray(xff) ? xff.join(",") : (xff ?? "")).split(",").map((x) => x.trim()).filter((x) => x !== "");
    if (list.length > 0) return list[list.length - 1];
  }
  return req.socket.remoteAddress ?? "unknown";
}

function cookie(req: IncomingMessage, name: string): string | null {
  const header = req.headers.cookie;
  if (!header) return null;
  for (const part of header.split(";")) {
    const eq = part.indexOf("=");
    if (eq === -1) continue;
    if (part.slice(0, eq).trim() === name) return part.slice(eq + 1).trim();
  }
  return null;
}

/** A body above the limit: it is not read further, the request is answered, then the connection is closed. */
class BodyTooLarge extends AccountError {
  constructor() {
    super("badRequest");
  }
}

function readBody(req: IncomingMessage): Promise<Buffer> {
  return new Promise((resolve, reject) => {
    const chunks: Buffer[] = [];
    let size = 0;
    const declared = Number(req.headers["content-length"]);
    if (Number.isFinite(declared) && declared > MAX_BODY_BYTES) {
      reject(new BodyTooLarge());
      return;
    }
    req.on("data", (chunk: Buffer) => {
      size += chunk.length;
      if (size > MAX_BODY_BYTES) {
        req.pause();
        req.removeAllListeners("data");
        reject(new BodyTooLarge());
        return;
      }
      chunks.push(chunk);
    });
    req.on("end", () => resolve(Buffer.concat(chunks)));
    req.on("error", () => reject(new AccountError("badRequest")));
  });
}

function isPlainObject(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v) && Object.getPrototypeOf(v) === Object.prototype;
}

const BASE_HEADERS: Record<string, string> = {
  "cache-control": "no-store",
  "x-content-type-options": "nosniff",
  "referrer-policy": "no-referrer",
  "cross-origin-resource-policy": "same-origin",
};

/** Returns a handler for requests under /api/. It answers every such request and never throws. */
export function createApi(deps: ApiDeps): (req: IncomingMessage, res: ServerResponse) => Promise<void> {
  const { service } = deps;
  const cfg = service.cfg;
  const cookieName = sessionCookieName(cfg);
  const secure = sessionCookieSecure(cfg);
  const cookieAttributes = `Path=/; HttpOnly; SameSite=Strict${secure ? "; Secure" : ""}`;

  function send(res: ServerResponse, status: number, body: unknown, extra: Record<string, string | string[]> = {}): void {
    const text = JSON.stringify(body);
    res.writeHead(status, { ...BASE_HEADERS, "content-type": "application/json; charset=utf-8", "content-length": String(Buffer.byteLength(text)), ...extra });
    res.end(text);
  }

  function setCookie(token: string): Record<string, string> {
    return { "set-cookie": `${cookieName}=${token}; ${cookieAttributes}; Max-Age=${Math.floor(cfg.sessions.sessionTtlMs / 1000)}` };
  }

  function clearCookie(): Record<string, string> {
    return { "set-cookie": `${cookieName}=; ${cookieAttributes}; Max-Age=0` };
  }

  function checkOrigin(req: IncomingMessage): void {
    const origin = req.headers.origin;
    const site = req.headers["sec-fetch-site"];
    if (req.method === "POST") {
      if (typeof origin !== "string" || !cfg.origins.includes(origin)) throw new AccountError("origin");
    } else if (typeof origin === "string" && !cfg.origins.includes(origin)) {
      throw new AccountError("origin");
    }
    if (typeof site === "string" && site !== "same-origin" && site !== "none") throw new AccountError("origin");
  }

  async function body(req: IncomingMessage): Promise<Record<string, unknown>> {
    const type = (req.headers["content-type"] ?? "").split(";")[0].trim().toLowerCase();
    if (type !== "application/json") throw new AccountError("badRequest");
    const raw = await readBody(req);
    let parsed: unknown;
    try {
      parsed = raw.length === 0 ? {} : JSON.parse(raw.toString("utf8"));
    } catch {
      throw new AccountError("badRequest");
    }
    if (!isPlainObject(parsed)) throw new AccountError("badRequest");
    return parsed;
  }

  async function route(req: IncomingMessage, res: ServerResponse): Promise<void> {
    const url = new URL(req.url ?? "/", "http://local");
    const path = url.pathname;
    const method = req.method ?? "GET";
    if (method !== "GET" && method !== "POST") {
      send(res, 405, { error: "badRequest" } satisfies AccountApiError, { allow: "GET, POST" });
      return;
    }
    checkOrigin(req);
    const caller = service.limiter.callerKey(callerAddress(req, deps.trustProxy));
    service.limit("api", caller);
    const token = cookie(req, cookieName);
    const key = `${method} ${path}`;
    // The body is read to its end before anything is decided about who is asking. A request can be held open for
    // minutes by sending its body slowly; a session looked up before that wait could be signed out, expired or
    // deleted by the time the body is complete. So: body first, then the session, then the action without a wait
    // in between (and the service asks the session again after every wait of its own).
    const b = method === "POST" ? await body(req) : {};

    switch (key) {
      case "GET /api/info":
        send(res, 200, service.info(deps.queueInfos()));
        return;
      case "GET /api/session": {
        // Never an error status: a page asks this before anything that could fail, so that being a guest leaves no
        // failed request behind.
        let signedIn = false;
        try {
          service.view(service.require(token));
          signedIn = true;
        } catch {
          signedIn = false;
        }
        send(res, 200, { accounts: true, signedIn });
        return;
      }
      case "GET /api/ladder": {
        const mode = url.searchParams.get("mode") ?? "";
        const q = MODE_ID.test(mode) ? deps.queueInfos().find((x) => x.mode === mode) : undefined;
        if (!q || !isRanked(q.level)) throw new AccountError("notFound");
        send(res, 200, service.ladder(q.mode, q.level));
        return;
      }
      case "POST /api/register/options":
        send(res, 200, await service.registerOptions(caller));
        return;
      case "POST /api/register/verify": {
        const done = await service.registerVerify(caller, b.flow, b.response);
        send(res, 200, done.view, setCookie(done.token as string));
        return;
      }
      case "POST /api/login/options":
        send(res, 200, await service.loginOptions(caller));
        return;
      case "POST /api/login/verify": {
        const done = await service.loginVerify(caller, b.flow, b.response, token);
        send(res, 200, done.view, done.token ? setCookie(done.token) : {});
        return;
      }
      case "POST /api/logout":
        service.logout(token);
        send(res, 200, {}, clearCookie());
        return;
      case "GET /api/account":
        send(res, 200, service.view(service.require(token)));
        return;
      case "GET /api/account/export":
        send(res, 200, service.exportData(service.require(token)), { "content-disposition": 'attachment; filename="cyberlane-account.json"' });
        return;
      case "POST /api/account/name": {
        const session = service.require(token);
        const view = service.setName(session, b.name);
        deps.renamed(session.accountId, view.displayName);
        send(res, 200, view);
        return;
      }
      case "GET /api/account/presets":
        send(res, 200, service.presets(service.require(token)));
        return;
      case "POST /api/account/presets":
        send(res, 200, service.setPresets(service.require(token), b.library));
        return;
      case "POST /api/account/delete":
        if (b.confirm !== "delete") throw new AccountError("badRequest");
        service.deleteAccount(service.require(token), b.confirmation);
        send(res, 200, {}, clearCookie());
        return;
      case "POST /api/confirm/options":
        send(res, 200, await service.confirmOptions(service.require(token), b.action, b.id));
        return;
      case "POST /api/confirm/verify":


        send(res, 200, await service.confirmVerify(service.require(token), b.flow, b.response));
        return;
      case "POST /api/passkeys/options":
        send(res, 200, await service.addPasskeyOptions(service.require(token), b.confirmation));
        return;
      case "POST /api/passkeys/verify":
        send(res, 200, await service.addPasskeyVerify(service.require(token), b.flow, b.response, b.label));
        return;
      case "POST /api/passkeys/label":
        send(res, 200, service.setPasskeyLabel(service.require(token), b.id, b.label));
        return;
      case "POST /api/passkeys/remove":
        send(res, 200, service.removePasskey(service.require(token), b.id, b.confirmation).view);
        return;
      case "POST /api/ticket":
        send(res, 200, service.ticket(service.require(token)));
        return;
      default:
        throw new AccountError("notFound");
    }
  }

  return async (req, res) => {
    try {
      await route(req, res);
    } catch (err) {
      if (res.headersSent) {
        res.end();
        return;
      }
      if (err instanceof AccountError) {
        const out: AccountApiError = { error: err.code };
        if (err.reason) out.reason = err.reason;
        if (err.retryAfter !== undefined) out.retryAfter = err.retryAfter;
        const extra: Record<string, string> = err.retryAfter !== undefined ? { "retry-after": String(err.retryAfter) } : {};
        // A token that no longer opens anything is taken out of the browser.
        if (err.code === "notSignedIn" && cookie(req, cookieName)) Object.assign(extra, clearCookie());
        if (err instanceof BodyTooLarge) {
          // The rest of the body is never read: answer, then drop the connection.
          res.once("finish", () => req.socket.destroy());
          send(res, 413, out, { ...extra, connection: "close" });
          return;
        }
        send(res, err.status, out, extra);
        return;
      }
      // Nothing of the request is logged: no address, no cookie, no body. The error's own text (from this code or
      // from SQLite) names tables and columns, not values.
      deps.log(`account interface: internal error: ${err instanceof Error ? `${err.name}: ${err.message.slice(0, 200)}` : typeof err}`);
      send(res, 500, { error: "internal" } satisfies AccountApiError);
    }
  };
}
