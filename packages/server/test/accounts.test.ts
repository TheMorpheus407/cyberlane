// The account interface over HTTP and the way a WebSocket connection proves its account.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { AccountView } from "@cyberlane/protocol";
import { PROTOCOL_VERSION } from "@cyberlane/protocol";
import { WebSocket } from "ws";
import { strangerKey } from "../../accounts/test/authenticator.ts";
import { accountOptions } from "../src/main.ts";
import { Browser, ORIGIN, startAccountServer } from "./accountHelpers.ts";
import { connect, sleep, TestClient } from "./helpers.ts";

test("http: registration, the session cookie and its attributes, sign-out, sign-in", async () => {
  const { server } = await startAccountServer();
  try {
    const info = await new Browser(server).get("/api/info");
    assert.equal(info.status, 200);
    assert.equal(info.body.rpId, "example.test");
    assert.equal(info.body.registration, "open");
    assert.deepEqual(
      (info.body.queues as { mode: string; ranked: boolean }[]).map((q) => [q.mode, q.ranked]),
      [["4v4-human", false]],
      "rated queues are omitted from the default public listing",
    );

    const b = new Browser(server);
    assert.equal((await b.get("/api/account")).status, 401);
    const view = await b.register();
    assert.match(view.displayName, /^[A-Za-z]+\d{4}$/);
    assert.equal(view.passkeys.length, 1);

    // The cookie: not readable by scripts, not sent across sites, https only, bound to the exact host.
    assert.equal(b.setCookies.length, 1);
    const attrs = b.setCookies[0].split(";").map((x) => x.trim());
    assert.ok(attrs[0].startsWith("__Host-cl_session="));
    for (const a of ["HttpOnly", "Secure", "SameSite=Strict", "Path=/"]) assert.ok(attrs.includes(a), a);
    assert.equal(attrs.some((a) => a.toLowerCase().startsWith("domain")), false);
    assert.ok(attrs.includes(`Max-Age=${12 * 3600}`));
    const token = attrs[0].split("=")[1];
    assert.ok(token.length >= 40);
    // The token is in the cookie and nowhere in the answer the page can read.
    assert.equal(JSON.stringify(view).includes(token), false);

    const me = await b.get("/api/account");
    assert.equal(me.status, 200);
    assert.equal(me.body.displayName, view.displayName);
    assert.equal(me.headers.get("cache-control"), "no-store");
    assert.equal(me.headers.get("x-content-type-options"), "nosniff");
    assert.equal(me.headers.get("access-control-allow-origin"), null, "no other site is given access");
    assert.equal("id" in me.body, false, "the account id is not part of the overview");

    assert.equal((await b.post("/api/logout")).status, 200);
    assert.equal(b.cookie, null, "sign-out clears the cookie");
    assert.equal((await b.get("/api/account")).status, 401);
    // The old token is dead on the server too, not just forgotten by the browser.
    assert.equal((await b.get("/api/account", { cookie: `__Host-cl_session=${token}` })).status, 401);

    const back = await b.login();
    assert.equal(back.status, 200);
    assert.equal(back.body.displayName, view.displayName);
    assert.notEqual(b.cookie, `__Host-cl_session=${token}`, "a new sign-in, a new token");
  } finally {
    await server.close();
  }
});

test("http: requests from other origins, without an origin, or of the wrong kind are refused", async () => {
  const { server } = await startAccountServer();
  try {
    const b = new Browser(server);
    await b.register();
    const evil = { origin: "https://evil.test" };
    // State-changing requests need the right Origin. The cookie alone does nothing.
    assert.equal((await b.post("/api/account/name", { name: "Hacked" }, evil)).status, 403);
    assert.equal((await b.post("/api/account/name", { name: "Hacked" }, { origin: "" })).status, 403, "no Origin header at all");
    assert.equal((await b.post("/api/account/name", { name: "Hacked" }, { origin: "null" })).status, 403);
    assert.equal((await b.post("/api/account/delete", { confirm: "delete" }, evil)).body.error, "origin");
    assert.equal((await b.post("/api/logout", {}, evil)).status, 403);
    assert.equal((await b.post("/api/register/options", {}, evil)).status, 403);
    // Reading across sites: the browser marks such a request, and it is refused.
    assert.equal((await b.get("/api/account", { "sec-fetch-site": "cross-site" })).status, 403);
    assert.equal((await b.get("/api/account/export", { origin: "https://evil.test" })).status, 403);
    assert.equal((await b.get("/api/account", { "sec-fetch-site": "same-origin" })).status, 200);
    // A HTML form cannot send JSON; anything else is not read.
    assert.equal((await b.post("/api/account/name", "name=Hacked", { "content-type": "application/x-www-form-urlencoded" })).status, 400);
    assert.equal((await b.post("/api/account/name", "name=Hacked", { "content-type": "text/plain" })).status, 400);
    assert.equal((await b.post("/api/account/name", "[1,2]")).status, 400);
    assert.equal((await b.post("/api/account/name", "{broken")).status, 400);
    assert.equal((await b.post("/api/account/name", JSON.stringify({ name: "x".repeat(70_000) }))).status, 413, "bodies are limited");
    assert.equal((await b.get("/api/nothing")).status, 404);
    assert.equal((await b.request("POST", "/api/account")).status, 404);
    const put = await fetch(server.httpUrl + "api/account", { method: "PUT", headers: { origin: ORIGIN } });
    assert.equal(put.status, 405);
    // After all that the name is what it was.
    assert.match((await b.get("/api/account")).body.displayName as string, /\d{4}$/);
  } finally {
    await server.close();
  }
});

test("http: sign-in failures are indistinguishable, and nothing of a token or an address reaches the log", async () => {
  const { server, logs } = await startAccountServer();
  try {
    const b = new Browser(server);
    await b.register();
    await b.post("/api/logout");

    const attempt = async (make: (options: Record<string, unknown>) => unknown, flowOverride?: string): Promise<string> => {
      const start = await b.post("/api/login/options");
      const r = await b.post("/api/login/verify", { flow: flowOverride ?? start.body.flow, response: make(start.body.options as Record<string, unknown>) });
      return `${r.status} ${JSON.stringify(r.body)} ${r.headers.get("set-cookie") ?? "-"}`;
    };
    const stranger = new Browser(server);
    const sr = await stranger.post("/api/register/options");
    stranger.device.create(sr.body.options as Record<string, unknown>); // a passkey this server never stored
    const answers = [
      await attempt((o) => stranger.device.get(o)), // unknown passkey: no such account
      await attempt((o) => b.device.get(o, { signWith: strangerKey() })), // known passkey, wrong signature
      await attempt((o) => b.device.get(o), "AAAAAAAAAAAAAAAAAAAAAAAA"), // unknown ceremony
      await attempt(() => ({ id: "AAAA", rawId: "AAAA", type: "public-key", response: {} })),
      await attempt(() => null),
    ];
    assert.deepEqual(answers, new Array(5).fill('401 {"error":"authFailed"} -'));

    // A full round with everything a log could leak, then the log is searched.
    const ok = await b.login();
    assert.equal(ok.status, 200);
    const token = (b.cookie as string).split("=")[1];
    const ticket = await b.ticket();
    const c = new TestClient(server.wsUrl);
    await c.opened();
    c.send({ t: "hello", v: PROTOCOL_VERSION, name: "x", ticket });
    await c.until(() => c.token !== "");
    c.send({ t: "create", mode: "1v1", map: "backstreet" });
    await c.until(() => c.room !== null);
    await b.post("/api/account/name", { name: "Trinity" });
    await b.deleteAccount();
    await c.until(() => c.closed, 5000, "the connection of the deleted account closes");
    const all = logs.join("\n");
    const credentialId = Array.from(b.device.credentials.keys())[0];
    for (const secret of [token, ticket, c.token, credentialId, "127.0.0.1", "::1"]) assert.equal(all.includes(secret), false, `the log contains ${secret.slice(0, 6)}...`);
    assert.ok(all.includes("created by an account"), "the log does say what happened");
    assert.equal(all.includes("Trinity"), false, "but not who did it");
  } finally {
    await server.close();
  }
});

test("http: name, passkeys, export, deletion", async () => {
  const { server } = await startAccountServer();
  try {
    const a = new Browser(server);
    const b = new Browser(server);
    await a.register();
    await b.register();

    // Names: checked characters, unique.
    assert.deepEqual((await a.post("/api/account/name", { name: "<script>" })).body, { error: "nameInvalid", reason: "characters" });
    assert.deepEqual((await a.post("/api/account/name", { name: "ab" })).body, { error: "nameInvalid", reason: "length" });
    assert.deepEqual((await a.post("/api/account/name", { name: "Admin" })).body, { error: "nameInvalid", reason: "reserved" });
    assert.equal((await a.post("/api/account/name", { name: "Neo" })).body.displayName, "Neo");
    const taken = await b.post("/api/account/name", { name: "n.e.o" });
    assert.equal(taken.status, 409);
    assert.equal(taken.body.error, "nameTaken");

    // A second passkey through the same interface, with a label.
    const backup = new Browser(server);
    const add = await a.post("/api/passkeys/options", { confirmation: await a.confirm("addPasskey") });
    assert.equal(add.status, 200);
    const added = await a.post("/api/passkeys/verify", { flow: add.body.flow, response: backup.device.create(add.body.options as Record<string, unknown>), label: "drawer key" });
    assert.equal(added.status, 200);
    const keys = (added.body as unknown as AccountView).passkeys;
    assert.equal(keys.length, 2);
    const backupId = keys.find((k) => !k.current)?.id as string;
    assert.equal((await a.post("/api/passkeys/label", { id: backupId, label: "<b>" })).status, 400);
    assert.equal((await a.post("/api/passkeys/label", { id: backupId, label: "desk" })).status, 200);
    // Another account can neither relabel nor remove it.
    assert.equal((await b.post("/api/passkeys/label", { id: backupId, label: "mine" })).status, 404);
    assert.equal((await b.post("/api/passkeys/remove", { id: backupId, confirmation: await b.confirm("removePasskey", backupId) })).status, 404);
    // The backup passkey opens the same account.
    assert.equal((await backup.login()).body.displayName, "Neo");
    const currentId = keys.find((k) => k.current)?.id as string;
    assert.equal((await a.post("/api/passkeys/remove", { id: currentId, confirmation: await a.confirm("removePasskey", currentId) })).body.error, "currentPasskey");
    // Removing needs its own confirmation, for this very passkey.
    assert.equal((await a.post("/api/passkeys/remove", { id: backupId })).body.error, "confirmationRequired");
    assert.equal((await a.post("/api/passkeys/remove", { id: backupId, confirmation: await a.confirm("addPasskey") })).body.error, "confirmationRequired");
    assert.equal((await a.post("/api/passkeys/remove", { id: backupId, confirmation: await a.confirm("removePasskey", backupId) })).status, 200);
    assert.equal((await backup.get("/api/account")).status, 401, "the session of the removed passkey ended");
    assert.equal((await backup.login()).status, 401);

    // Export: a download with everything.
    const exp = await a.get("/api/account/export");
    assert.equal(exp.status, 200);
    assert.match(exp.headers.get("content-disposition") ?? "", /attachment; filename="cyberlane-account.json"/);
    assert.equal(exp.body.format, "cyberlane-account-export/1");
    assert.equal((exp.body.account as { displayName: string }).displayName, "Neo");
    assert.equal((exp.body.passkeys as unknown[]).length, 1);
    assert.equal((exp.body.ownership as unknown[]).length, 10);

    // Deletion: needs the word, removes the account, ends the session.
    assert.equal((await a.post("/api/account/delete", { confirmation: await a.confirm("deleteAccount") })).status, 400);
    assert.equal((await a.post("/api/account/delete", { confirm: "delete" })).body.error, "confirmationRequired");
    assert.equal((await a.deleteAccount()).status, 200);
    assert.equal(a.cookie, null);
    assert.equal((await a.login()).status, 401, "the passkey opens nothing any more");
    assert.equal(server.accounts?.store.stats().accounts, 1);
    // The name is free for somebody else.
    assert.equal((await b.post("/api/account/name", { name: "Neo" })).status, 200);
  } finally {
    await server.close();
  }
});

test("http: sensitive actions ask for the passkey again after a while; limits answer 429 with Retry-After", async () => {
  let now = Date.UTC(2026, 10, 16, 12);
  const { server } = await startAccountServer({ accounts: { rpId: "example.test", origins: [ORIGIN], clock: () => now, limits: { register: { limit: 1, windowMs: 3600_000 } } } });
  try {
    const b = new Browser(server);
    await b.register();

    // One registration per caller and hour on this server: the second is refused and told when to come back.
    const second = new Browser(server);
    const start = await second.post("/api/register/options");
    const refused = await second.post("/api/register/verify", { flow: start.body.flow, response: second.device.create(start.body.options as Record<string, unknown>) });
    assert.equal(refused.status, 429);
    assert.equal(refused.body.error, "rateLimited");
    assert.ok(Number(refused.headers.get("retry-after")) > 0 && Number(refused.headers.get("retry-after")) <= 3600);
    assert.equal(server.accounts?.store.stats().accounts, 1);

    // Sensitive actions ask for the passkey every time, also seconds after a sign-in: the cookie alone is refused.
    assert.deepEqual((await b.post("/api/passkeys/options")).body, { error: "confirmationRequired" });
    assert.equal((await b.post("/api/account/delete", { confirm: "delete" })).status, 403);
    assert.equal((await b.get("/api/account")).status, 200, "reading is still fine");
    const cookieBefore = b.cookie;
    assert.equal((await b.login()).status, 200);
    assert.equal(b.cookie, cookieBefore, "a second sign-in on a live session keeps its token");
    assert.deepEqual((await b.post("/api/passkeys/options")).body, { error: "confirmationRequired" }, "and is no licence either");
    // A confirmation is a token for one use, and the answer of the verify step sets no cookie.
    const start2 = await b.post("/api/confirm/options", { action: "addPasskey" });
    const confirmed = await b.post("/api/confirm/verify", { flow: start2.body.flow, response: b.device.get(start2.body.options as Record<string, unknown>) });
    assert.deepEqual(Object.keys(confirmed.body).sort(), ["confirmation", "expiresIn"]);
    assert.equal(confirmed.body.expiresIn, 120);
    assert.equal(confirmed.headers.get("set-cookie"), null);
    assert.equal((await b.post("/api/passkeys/options", { confirmation: confirmed.body.confirmation })).status, 200);
    assert.equal((await b.post("/api/passkeys/options", { confirmation: confirmed.body.confirmation })).body.error, "confirmationRequired");
    assert.equal((await b.post("/api/confirm/options", { action: "rename" })).status, 400);
    now += 12 * 3600_000;
    assert.equal((await b.get("/api/account")).status, 401, "the session ended after twelve hours");
  } finally {
    await server.close();
  }
});

test("websocket: a ticket proves the account; the name is the server's, not the client's; guests stay guests", async () => {
  const { server } = await startAccountServer();
  try {
    const b = new Browser(server);
    await b.register();
    await b.post("/api/account/name", { name: "Kestrel" });

    const c = await b.connect(server, "Admin<script>");
    const welcome = c.last("welcome");
    assert.equal(welcome?.account, true);
    assert.equal(welcome?.name, "Kestrel", "what the client claims as its name is ignored for an account");
    c.send({ t: "create", mode: "1v1", map: "backstreet" });
    await c.until(() => c.room !== null);
    assert.deepEqual(c.room?.seats[0].human, { name: "Kestrel", connected: true, account: true });
    assert.equal(c.room?.kind, "custom");
    assert.equal(c.room?.ranked, false);
    // A second hello cannot rename an account.
    c.send({ t: "hello", v: PROTOCOL_VERSION, name: "Impostor" });
    await c.until(() => c.count("welcome") === 2);
    assert.equal(c.last("welcome")?.name, "Kestrel");
    // A rename through the account interface shows up in the room.
    await b.post("/api/account/name", { name: "Kestrel2" });
    await c.until(() => c.room?.seats[0].human?.name === "Kestrel2", 5000, "the new name in the room");

    // A guest joins the same room: marked as not an account, even when claiming the account's name.
    const guest = await connect(server.wsUrl, "Kestrel2");
    guest.send({ t: "join", code: c.room?.code });
    await guest.until(() => guest.room !== null);
    assert.equal(guest.last("welcome")?.account, undefined);
    const seats = guest.room?.seats.map((s) => s.human);
    assert.deepEqual(seats, [
      { name: "Kestrel2", connected: true, account: true },
      { name: "Kestrel2", connected: true },
    ]);
    // Guests have no queue and no party.
    guest.send({ t: "queue", mode: "1v1" });
    guest.send({ t: "party", op: "create" });
    await guest.until(() => guest.errors().length >= 2);
    assert.deepEqual(guest.errors(), ["accountRequired", "accountRequired"]);

    // A ticket works once; a made-up one not at all; a connection that fails its ticket gets no session.
    const ticket = await b.ticket();
    const first = new TestClient(server.wsUrl);
    await first.opened();
    first.send({ t: "hello", v: PROTOCOL_VERSION, name: "x", ticket });
    await first.until(() => first.token !== "");
    // (the account's earlier connection ended: one live connection per account)
    await c.until(() => c.closed, 5000, "the older connection closes");
    assert.equal(c.closeCode, 4001);
    const replay = new TestClient(server.wsUrl);
    await replay.opened();
    replay.send({ t: "hello", v: PROTOCOL_VERSION, name: "x", ticket });
    await replay.until(() => replay.errors().length > 0);
    assert.deepEqual(replay.errors(), ["badTicket"]);
    replay.send({ t: "create", mode: "1v1", map: "backstreet" });
    await replay.until(() => replay.errors().length > 1);
    assert.deepEqual(replay.errors(), ["badTicket", "helloFirst"]);
    replay.send({ t: "hello", v: PROTOCOL_VERSION, name: "x", ticket: "A".repeat(43) });
    await replay.until(() => replay.errors().length > 2);
    assert.equal(replay.errors()[2], "badTicket");

    // Signing out ends the account's connection.
    await b.post("/api/logout");
    await first.until(() => first.closed, 5000, "the connection of a signed-out account closes");
    assert.equal(first.closeCode, 4001);
    guest.close();
    replay.close();
  } finally {
    await server.close();
  }
});

test("websocket: a session token keeps a seat, not an account: after the account session ended it resumes as a guest", async () => {
  let now = Date.UTC(2026, 10, 16, 12);
  const { server } = await startAccountServer({ accounts: { rpId: "example.test", origins: [ORIGIN], clock: () => now } });
  try {
    const b = new Browser(server);
    await b.register();
    const c = await b.connect(server);
    assert.equal(c.last("welcome")?.account, true);
    c.send({ t: "create", mode: "1v1", map: "backstreet" });
    await c.until(() => c.room !== null);
    const code = c.room?.code;

    // While the account session lives, a reconnect with the session token alone is still the account's.
    c.ws.terminate();
    await c.until(() => c.closed);
    const again = await connect(server.wsUrl, "Typed Name", c.token);
    assert.equal(again.last("welcome")?.account, true);
    await again.until(() => again.room !== null);
    assert.equal(again.room?.code, code);
    assert.equal(again.room?.seats[0].human?.account, true);

    // Twelve hours later the account session is over. The token still finds the room and the seat, as a guest.
    again.ws.terminate();
    await again.until(() => again.closed);
    now += 12 * 3600_000 + 1;
    const late = await connect(server.wsUrl, "Typed Name", c.token);
    assert.equal(late.last("welcome")?.account, undefined);
    assert.equal(late.last("welcome")?.name, "Typed Name");
    await late.until(() => late.room !== null);
    assert.deepEqual(late.room?.seats[0].human, { name: "Typed Name", connected: true });
    late.send({ t: "queue", mode: "1v1" });
    await late.until(() => late.errors().length > 0);
    assert.deepEqual(late.errors(), ["accountRequired"]);
    late.close();
  } finally {
    await server.close();
  }
});

test("websocket: a page from another origin cannot open the socket; a client without an origin can", async () => {
  const { server } = await startAccountServer();
  try {
    const open = (origin?: string): Promise<string> =>
      new Promise((resolve) => {
        const ws = new WebSocket(server.wsUrl, origin ? { origin } : {});
        ws.on("open", () => {
          ws.close();
          resolve("open");
        });
        ws.on("unexpected-response", (_req, res) => resolve(String(res.statusCode)));
        ws.on("error", () => resolve("error"));
      });
    assert.equal(await open("https://evil.test"), "403");
    assert.equal(await open("http://play.example.test"), "403");
    assert.equal(await open(ORIGIN), "open");
    assert.equal(await open(), "open");
    await sleep(50);
  } finally {
    await server.close();
  }
});

test("a server without accounts is what it was: no interface, no queue, tickets refused", async () => {
  const { startServer } = await import("../src/index.ts");
  const server = await startServer({ port: 0, log: () => {} });
  try {
    const r = await fetch(server.httpUrl + "api/info");
    assert.equal(r.status, 200, "one answer that says so, so that a page can ask without a failed request");
    assert.deepEqual(await r.json(), { accounts: false, signedIn: false });
    assert.equal((await fetch(server.httpUrl + "api/account")).status, 404);
    assert.equal(server.accounts, null);
    const c = await connect(server.wsUrl, "Guest");
    c.send({ t: "queue", mode: "1v1" });
    await c.until(() => c.errors().length > 0);
    assert.deepEqual(c.errors(), ["accountRequired"]);
    const t = new TestClient(server.wsUrl);
    await t.opened();
    t.send({ t: "hello", v: PROTOCOL_VERSION, name: "x", ticket: "A".repeat(43) });
    await t.until(() => t.errors().length > 0);
    assert.deepEqual(t.errors(), ["accountRequired"]);
    c.close();
    t.close();
  } finally {
    await server.close();
  }
});

test("command line: accounts need an origin; the relying-party id defaults to the origin's host", () => {
  assert.equal(accountOptions(["--port", "1"]), undefined);
  assert.throws(() => accountOptions(["--accounts-db", "x.db"]), /--origin/);
  const o = accountOptions(["--accounts-db", "x.db", "--origin", "https://play.example.org", "--origin=https://example.org", "--registration", "closed", "--inactive-days", "365"]);
  assert.equal(o?.rpId, "play.example.org");
  assert.deepEqual(o?.origins, ["https://play.example.org", "https://example.org"]);
  assert.equal(o?.registration, "closed");
  assert.equal(o?.inactiveAccountDays, 365);
  assert.equal(accountOptions(["--accounts-db", "x.db", "--origin", "https://play.example.org", "--rp-id", "example.org"])?.rpId, "example.org");
  assert.throws(() => accountOptions(["--accounts-db", "x.db", "--origin", "https://a.b", "--registration", "maybe"]));
});
