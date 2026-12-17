// A scripted "browser" for the account tests: it speaks the account interface over HTTP the way a page would
// (Origin header, JSON bodies, a cookie jar of one cookie) and answers the WebAuthn ceremonies with the software
// authenticator of the accounts package. No real browser is involved.
import { cpSync, mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { CONTENT_DIR } from "@cyberlane/league";
import type { AccountView } from "@cyberlane/protocol";
import { PROTOCOL_VERSION } from "@cyberlane/protocol";
import { SoftAuthenticator } from "../../accounts/test/authenticator.ts";
import type { RunningServer, ServerOptions } from "../src/index.ts";
import { startServer } from "../src/index.ts";
import { TestClient } from "./helpers.ts";

/** The origin the test server believes its pages are served from. The tests talk to 127.0.0.1 and claim it. */
export const ORIGIN = "https://play.example.test";
export const RP_ID = "example.test";

export interface Reply {
  status: number;
  body: Record<string, unknown>;
  headers: Headers;
}

export class Browser {
  readonly device: SoftAuthenticator;
  /** The session cookie as `name=value`, or null. */
  cookie: string | null = null;
  /** Every Set-Cookie header seen, for the tests of its attributes. */
  readonly setCookies: string[] = [];
  origin: string;

  private readonly base: string;

  constructor(server: RunningServer, origin = ORIGIN) {
    this.base = server.httpUrl.replace(/\/$/, "");
    this.origin = origin;
    this.device = new SoftAuthenticator({ origin, rpId: RP_ID });
  }

  async request(method: "GET" | "POST", path: string, body?: unknown, headers: Record<string, string> = {}): Promise<Reply> {
    const h: Record<string, string> = { ...headers };
    if (method === "POST") {
      if (!("origin" in h)) h.origin = this.origin;
      if (!("content-type" in h)) h["content-type"] = "application/json";
    }
    for (const k of Object.keys(h)) if (h[k] === "") delete h[k];
    if (this.cookie && !("cookie" in h)) h.cookie = this.cookie;
    const res = await fetch(this.base + path, { method, headers: h, body: method === "POST" ? (typeof body === "string" ? body : JSON.stringify(body ?? {})) : undefined });
    for (const sc of res.headers.getSetCookie()) {
      this.setCookies.push(sc);
      const pair = sc.split(";")[0];
      this.cookie = pair.endsWith("=") ? null : pair;
    }
    const text = await res.text();
    let parsed: Record<string, unknown> = {};
    try {
      parsed = JSON.parse(text) as Record<string, unknown>;
    } catch {
      parsed = { raw: text };
    }
    return { status: res.status, body: parsed, headers: res.headers };
  }

  post(path: string, body?: unknown, headers?: Record<string, string>): Promise<Reply> {
    return this.request("POST", path, body, headers);
  }

  get(path: string, headers?: Record<string, string>): Promise<Reply> {
    return this.request("GET", path, undefined, headers);
  }

  /** Creates an account with this browser's authenticator and stays signed in. */
  async register(): Promise<AccountView> {
    const start = await this.post("/api/register/options");
    if (start.status !== 200) throw new Error(`register/options: ${start.status} ${JSON.stringify(start.body)}`);
    const done = await this.post("/api/register/verify", { flow: start.body.flow, response: this.device.create(start.body.options as Record<string, unknown>) });
    if (done.status !== 200) throw new Error(`register/verify: ${done.status} ${JSON.stringify(done.body)}`);
    return done.body as unknown as AccountView;
  }

  async login(): Promise<Reply> {
    const start = await this.post("/api/login/options");
    return this.post("/api/login/verify", { flow: start.body.flow, response: this.device.get(start.body.options as Record<string, unknown>) });
  }

  /**
   * Confirms one sensitive action with a passkey (this browser's authenticator unless another is given) and returns
   * the one-time confirmation the action must carry.
   */
  async confirm(action: "addPasskey" | "removePasskey" | "deleteAccount", id?: string, device: SoftAuthenticator = this.device): Promise<string> {
    const start = await this.post("/api/confirm/options", id === undefined ? { action } : { action, id });
    if (start.status !== 200) throw new Error(`confirm/options: ${start.status} ${JSON.stringify(start.body)}`);
    const done = await this.post("/api/confirm/verify", { flow: start.body.flow, response: device.get(start.body.options as Record<string, unknown>) });
    if (done.status !== 200) throw new Error(`confirm/verify: ${done.status} ${JSON.stringify(done.body)}`);
    return done.body.confirmation as string;
  }

  /** Deletes the signed-in account the way the page does: confirm with the passkey, then delete. */
  async deleteAccount(): Promise<Reply> {
    return this.post("/api/account/delete", { confirm: "delete", confirmation: await this.confirm("deleteAccount") });
  }

  async ticket(): Promise<string> {
    const r = await this.post("/api/ticket");
    if (r.status !== 200) throw new Error(`ticket: ${r.status} ${JSON.stringify(r.body)}`);
    return r.body.ticket as string;
  }

  /** Opens a WebSocket connection as this account: fetches a ticket and presents it in the hello. */
  async connect(server: RunningServer, claimedName = "Claimed"): Promise<TestClient> {
    const ticket = await this.ticket();
    const c = new TestClient(server.wsUrl);
    await c.opened();
    c.send({ t: "hello", v: PROTOCOL_VERSION, name: claimedName, ticket });
    await c.until(() => c.token !== "" || c.errors().length > 0, 5000, "welcome");
    return c;
  }
}

/**
 * A copy of the published content in a temporary directory in which the short modes have fragile structures, so
 * that a whole match (first wave to destroyed Core) is over after a few minutes of game time. The rules, the maps,
 * the bots and the server are the real ones; only these numbers differ. Remove the directory after the test.
 */
export function shortMatchContent(): string {
  const dir = mkdtempSync(join(tmpdir(), "cyberlane-content-"));
  cpSync(join(CONTENT_DIR, "maps"), join(dir, "maps"), { recursive: true });
  for (const f of ["balance.json", "pricing.json"]) cpSync(join(CONTENT_DIR, f), join(dir, f));
  const modes = JSON.parse(readFileSync(join(CONTENT_DIR, "modes.json"), "utf8")) as Record<string, { balanceOverrides?: { structures?: Record<string, { integrity?: number; attack?: { damage?: number } }> } }>;
  for (const id of ["1v1", "2v2"]) {
    const structures = ((modes[id].balanceOverrides ??= {}).structures ??= {});
    for (const [kind, integrity] of [["outer", 120], ["middle", 120], ["gate", 150], ["core", 250]] as const) {
      const s = (structures[kind] ??= {});
      s.integrity = integrity;
      // Structures that barely hurt: the first waves that arrive take them down instead of dying under them.
      (s.attack ??= {}).damage = 5;
    }
  }
  writeFileSync(join(dir, "modes.json"), JSON.stringify(modes));
  return dir;
}

export interface AccountServer {
  server: RunningServer;
  logs: string[];
}

/** A server with accounts on an in-memory database. Everything it logs is kept for the tests that read the log. */
export async function startAccountServer(options: ServerOptions = {}): Promise<AccountServer> {
  const logs: string[] = [];
  const server = await startServer({
    port: 0,
    log: (line) => logs.push(line),
    ...options,
    accounts: { rpId: RP_ID, origins: [ORIGIN], ...options.accounts },
  });
  return { server, logs };
}
