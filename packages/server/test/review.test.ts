// Regression tests of the hardening of sessions, sign-ins and bookings (docs/accounts.md, section 13), over the real HTTP
// interface and WebSocket of a server on 127.0.0.1.
import assert from "node:assert/strict";
import { rmSync } from "node:fs";
import { request } from "node:http";
import { test } from "node:test";
import type { AccountView, MatchResult, ServerMessage } from "@cyberlane/protocol";
import { PROTOCOL_VERSION } from "@cyberlane/protocol";
import type { RunningServer } from "../src/index.ts";
import { Browser, ORIGIN, RP_ID, shortMatchContent, startAccountServer } from "./accountHelpers.ts";
import type { TestClient } from "./helpers.ts";
import { sleep } from "./helpers.ts";

/** A POST whose body is sent in two parts, with something happening in between. */
function slowPost(server: RunningServer, path: string, cookie: string, body: string, between: () => Promise<void>): Promise<{ status: number; body: Record<string, unknown> }> {
  return new Promise((resolve, reject) => {
    const req = request(
      { host: "127.0.0.1", port: server.port, path, method: "POST", headers: { origin: ORIGIN, cookie, "content-type": "application/json", "content-length": Buffer.byteLength(body) } },
      (res) => {
        const chunks: Buffer[] = [];
        res.on("data", (c: Buffer) => chunks.push(c));
        res.on("end", () => resolve({ status: res.statusCode ?? 0, body: JSON.parse(Buffer.concat(chunks).toString("utf8") || "{}") as Record<string, unknown> }));
      },
    );
    req.on("error", reject);
    // Everything but the last byte, so that the server has the headers and the cookie and waits for the rest.
    req.write(body.slice(0, -1));
    setTimeout(() => {
      between().then(() => req.end(body.slice(-1)), reject);
    }, 300);
  });
}

function resultOf(c: TestClient): MatchResult | undefined {
  return (c.last("result") as Extract<ServerMessage, { t: "result" }> | undefined)?.result;
}

test("a request held open across a sign-out cannot add a passkey or delete the account", async () => {
  const { server } = await startAccountServer();
  try {
    const owner = new Browser(server);
    await owner.register();
    const cookie = owner.cookie as string;
    const store = server.accounts!.store;

    // The attacker has the cookie. They prepare a passkey of their own and send all but the end of the request.
    const attacker = new Browser(server);
    attacker.cookie = cookie;
    const start = await attacker.post("/api/passkeys/options", { confirmation: await owner.confirm("addPasskey") });
    assert.equal(start.status, 200);
    const payload = JSON.stringify({ flow: start.body.flow, response: attacker.device.create(start.body.options as Record<string, unknown>), label: "" });
    const held = await slowPost(server, "/api/passkeys/verify", cookie, payload, async () => {
      // Meanwhile the owner signs out.
      assert.equal((await owner.post("/api/logout")).status, 200);
    });
    assert.deepEqual({ status: held.status, error: held.body.error }, { status: 401, error: "notSignedIn" });
    assert.equal(store.stats().passkeys, 1, "the attacker's passkey was not added");
    assert.equal((await attacker.login()).status, 401, "and opens nothing");

    // The same with a deletion that was waiting.
    assert.equal((await owner.login()).status, 200);
    const cookie2 = owner.cookie as string;
    const del = await slowPost(server, "/api/account/delete", cookie2, JSON.stringify({ confirm: "delete", confirmation: await owner.confirm("deleteAccount") }), async () => {
      assert.equal((await owner.post("/api/logout")).status, 200);
    });
    assert.equal(del.status, 401);
    assert.equal(store.stats().accounts, 1, "the account is still there");

    // And with a rename, a label and a ticket: no authenticated request outlives its session.
    assert.equal((await owner.login()).status, 200);
    for (const [path, body] of [["/api/account/name", { name: "Mallory" }], ["/api/ticket", {}], ["/api/passkeys/options", {}]] as const) {
      const cookieN = owner.cookie as string;
      const r = await slowPost(server, path, cookieN, JSON.stringify(body), async () => {
        await owner.post("/api/logout");
      });
      assert.equal(r.status, 401, path);
      assert.equal((await owner.login()).status, 200);
    }
    assert.notEqual(((await owner.get("/api/account")).body as unknown as AccountView).displayName, "Mallory");
  } finally {
    await server.close();
  }
});

test("a connection does not stay an account's after its session expired, was evicted, or its account was deleted", async () => {
  let now = Date.UTC(2026, 10, 16, 12);
  const { server } = await startAccountServer({ accounts: { rpId: RP_ID, origins: [ORIGIN], clock: () => now, sessions: { maxSessionsPerAccount: 2 } } });
  try {
    const b = new Browser(server);
    await b.register();
    await b.post("/api/account/name", { name: "Expiring" });
    const c = await b.connect(server);
    c.send({ t: "create", mode: "1v1", map: "backstreet" });
    await c.until(() => c.room !== null);
    assert.deepEqual(c.room?.seats[0].human, { name: "Expiring", connected: true, account: true });

    // Twelve hours pass with the socket open. The next thing the connection sends is a guest's.
    now += 12 * 3600_000 + 1;
    c.send({ t: "hello", v: PROTOCOL_VERSION, name: "Typed" });
    await c.until(() => c.count("welcome") === 2);
    assert.equal(c.last("welcome")?.account, undefined, "a second hello does not bring the account back");
    await c.until(() => c.room?.seats[0].human?.account === undefined, 5000, "the room to show a guest");
    assert.equal(c.room?.code !== undefined, true, "the seat in the room is kept");
    c.send({ t: "party", op: "create" });
    await c.until(() => c.errors().length > 0);
    assert.deepEqual(c.errors(), ["accountRequired"]);

    // Without any message from the client, the server's housekeeping does the same.
    assert.equal((await b.login()).status, 200);
    const d = await b.connect(server);
    assert.equal(d.last("welcome")?.account, true);
    now += 12 * 3600_000 + 1;
    server.housekeeping();
    await d.until(() => d.count("welcome") === 2, 5000, "a welcome that says the connection is a guest's now");
    assert.equal(d.last("welcome")?.account, undefined);

    // Eviction: the account signs in more often than it may have sessions. The connection of the session that was
    // pushed out is closed, and it cannot be overlooked later.
    assert.equal((await b.login()).status, 200);
    const e = await b.connect(server);
    const more = [new Browser(server), new Browser(server)];
    for (const m of more) {
      for (const [k, v] of b.device.credentials) m.device.credentials.set(k, v);
      assert.equal((await m.login()).status, 200);
    }
    await e.until(() => e.closed, 5000, "the connection of the evicted session to close");
    assert.equal(e.closeCode, 4001);

    // The account is deleted behind the server's back (the operator's command). Its connection is closed at the
    // next housekeeping, and until then it can neither queue nor open a party.
    const f = await more[1].connect(server);
    assert.equal(f.last("welcome")?.account, true);
    const id = (server.accounts!.store.db.prepare("SELECT id FROM account WHERE kind = 'player'").get() as { id: string }).id;
    server.accounts!.store.deleteAccount(id, now);
    f.send({ t: "queue", mode: "1v1" });
    await f.until(() => f.errors().length > 0);
    assert.deepEqual(f.errors(), ["accountRequired"]);
    server.housekeeping();
    await f.until(() => f.closed, 5000, "the connection of the deleted account to close");
    assert.equal(f.closeCode, 4001);
    c.close();
    d.close();
  } finally {
    await server.close();
  }
});

test("re-confirmation over HTTP: another account's passkey is refused and the cookie stays the first account's", async () => {
  let now = Date.UTC(2026, 10, 16, 12);
  const { server } = await startAccountServer({ accounts: { rpId: RP_ID, origins: [ORIGIN], clock: () => now } });
  try {
    const a = new Browser(server);
    const b = new Browser(server);
    await a.register();
    await b.register();
    await a.post("/api/account/name", { name: "Alpha" });
    await b.post("/api/account/name", { name: "Beta" });
    assert.equal((await a.post("/api/account/delete", { confirm: "delete" })).body.error, "confirmationRequired");

    // In A's browser the person picks B's passkey when asked to confirm.
    const cookieBefore = a.cookie;
    const start = await a.post("/api/confirm/options", { action: "deleteAccount" });
    assert.equal(start.status, 200);
    const wrong = await a.post("/api/confirm/verify", { flow: start.body.flow, response: b.device.get(start.body.options as Record<string, unknown>) });
    assert.deepEqual({ status: wrong.status, body: wrong.body }, { status: 401, body: { error: "authFailed" } });
    assert.equal(a.cookie, cookieBefore, "no cookie was set");
    assert.equal((await a.get("/api/account")).body.displayName, "Alpha", "the browser is still signed in to A");
    // The deletion that was pending is not carried out, on either account.
    assert.equal((await a.post("/api/account/delete", { confirm: "delete" })).body.error, "confirmationRequired");
    assert.equal(server.accounts!.store.stats().accounts, 2);

    // Confirming needs a session at all, and the right passkey makes the action possible.
    assert.equal((await new Browser(server).post("/api/confirm/options", { action: "deleteAccount" })).status, 401);
    const again = await a.post("/api/confirm/options", { action: "deleteAccount" });
    const ok = await a.post("/api/confirm/verify", { flow: again.body.flow, response: a.device.get(again.body.options as Record<string, unknown>) });
    assert.equal(ok.status, 200);
    assert.equal(typeof ok.body.confirmation, "string");
    assert.equal(a.cookie, cookieBefore, "a confirmation issues no session token");
    assert.equal((await a.post("/api/account/delete", { confirm: "delete", confirmation: ok.body.confirmation })).status, 200);
    assert.equal((await b.get("/api/account")).body.displayName, "Beta", "B was never touched");
  } finally {
    await server.close();
  }
});

const FAST = { seed: 4242, queue: { tickMs: 50, statusEveryTicks: 2, rated: true }, accounts: { rpId: RP_ID, origins: [ORIGIN], matchmaking: { botFillAfterMs: 400 } } };

test("an account deleted during a queue match does not cost the others their result (match played to the end)", async () => {
  const contentDir = shortMatchContent();
  // A moderate clock: the deletion below is an HTTP request in the middle of the match, and with a very fast clock
  // the match loop holds the process for seconds at a time under the test runner on a busy machine.
  const { server, logs } = await startAccountServer({ ...FAST, speed: 40, contentDir });
  try {
    const store = server.accounts!.store;
    const ba = new Browser(server);
    const bb = new Browser(server);
    await ba.register();
    await bb.register();
    await ba.post("/api/account/name", { name: "Stays" });
    await bb.post("/api/account/name", { name: "Deletes" });
    const a = await ba.connect(server);
    const b = await bb.connect(server);
    a.send({ t: "queue", mode: "2v2" });
    b.send({ t: "queue", mode: "2v2" });
    await a.until(() => a.start !== null && b.start !== null, 15000, "match start");

    // One of the two deletes the account while the match runs.
    assert.equal((await bb.deleteAccount()).status, 200);
    await b.until(() => b.closed, 5000, "the deleted account's connection to close");
    assert.equal(store.stats().accounts, 1);

    const enemyCore = a.start!.map.structures.find((s) => s.kind === "core" && s.team !== a.start!.team)!;
    const push = setInterval(() => {
      if (resultOf(a) === undefined) a.cmd({ type: "attackMove", x: enemyCore.x, y: enemyCore.y });
    }, 250);
    try {
      await a.until(() => resultOf(a) !== undefined, 400000, "the result for the player who stayed");
    } finally {
      clearInterval(push);
    }
    const winner = a.room?.lastWinner;
    assert.equal(resultOf(a)?.outcome, winner === a.start!.team ? "win" : "loss");
    const rating = store.db.prepare("SELECT r.matches FROM rating r JOIN account a ON a.id = r.account_id WHERE a.display_name = 'Stays'").get() as { matches: number } | undefined;
    assert.equal(rating?.matches, 1, "the rating of the player who stayed was written");
    assert.deepEqual({ ...(store.db.prepare("SELECT outcome, winner FROM match").get() as object) }, { outcome: "finished", winner });
    const seats = store.db.prepare("SELECT account_id, is_bot, left_early, mu_before FROM match_player ORDER BY seat").all() as { account_id: string | null; is_bot: number; left_early: number; mu_before: number | null }[];
    assert.equal(seats.length, 4);
    const erased = seats.filter((s) => s.is_bot === 0 && s.account_id === null);
    assert.deepEqual(erased.map((s) => ({ ...s })), [{ account_id: null, is_bot: 0, left_early: 1, mu_before: null }], "the erased player's seat carries no link and no numbers");
    assert.equal(store.stats().accounts, 1, "the erased account was not brought back");
    assert.equal(logs.some((l) => l.includes("booking a match failed")), false);
    a.close();
  } finally {
    await server.close();
    rmSync(contentDir, { recursive: true, force: true });
  }
});

test("a booking that fails in the database is not marked as done; it is tried again and then reaches the player", async () => {
  const { server, logs } = await startAccountServer({ ...FAST, speed: 1 });
  try {
    const accounts = server.accounts!;
    const browser = new Browser(server);
    await browser.register();
    const c = await browser.connect(server);
    c.send({ t: "queue", mode: "1v1" });
    await c.until(() => c.start !== null, 15000, "match start");
    // The database refuses the first two writes of this match (a full disk, a lock).
    const real = accounts.recordMatch.bind(accounts);
    let failures = 0;
    accounts.recordMatch = (report) => {
      if (failures < 2) {
        failures++;
        throw new Error("database is locked");
      }
      return real(report);
    };
    c.send({ t: "leave" });
    await c.until(() => resultOf(c) !== undefined, 5000, "the result after the retries");
    assert.equal(failures, 2);
    assert.equal(server.queue!.pendingBookings(), 0);
    assert.equal(accounts.store.stats().matches, 1, "booked once");
    assert.equal(logs.filter((l) => l.includes("it will be tried again")).length, 2);
    c.close();
  } finally {
    await server.close();
  }
});

test("a session that runs out during a queue match keeps the seat and still gets the result; a hello after the account was deleted is a guest's", async () => {
  let now = Date.UTC(2026, 10, 16, 12);
  const { server } = await startAccountServer({ ...FAST, speed: 1, accounts: { ...FAST.accounts, clock: () => now } });
  try {
    const browser = new Browser(server);
    await browser.register();
    await browser.post("/api/account/name", { name: "Longplay" });
    const c = await browser.connect(server);
    c.send({ t: "queue", mode: "1v1" });
    await c.until(() => c.last("queue")?.queue?.mode === "1v1", 5000, "the search");
    now += 1000; // the test's clock stands still otherwise, and the wait before bots fill in would never pass
    await c.until(() => c.start !== null, 15000, "match start");
    const seat = c.room?.you;

    // The account session ends in the middle of the match. The connection becomes a guest's and keeps its seat.
    now += 12 * 3600_000 + 1;
    server.housekeeping();
    await c.until(() => c.count("welcome") === 2, 5000, "the welcome that says guest");
    assert.equal(c.last("welcome")?.account, undefined);
    assert.equal(c.room?.you, seat);
    assert.equal(server.rooms().length, 1, "the match goes on");
    // The match ends (here: the player leaves). The result is booked for the account that was seated, and the
    // connection on the seat is told, although it is no longer the account's.
    c.send({ t: "leave" });
    await c.until(() => resultOf(c) !== undefined, 5000, "the result");
    assert.equal(resultOf(c)?.outcome, "loss");
    assert.equal(server.accounts!.store.stats().matches, 1);

    // The operator deletes the account while one of its connections is open. A hello on that connection does not
    // keep the account, and does not keep its name either.
    assert.equal((await browser.login()).status, 200);
    const d = await browser.connect(server);
    assert.equal(d.last("welcome")?.name, "Longplay");
    const id = (server.accounts!.store.db.prepare("SELECT id FROM account WHERE kind = 'player'").get() as { id: string }).id;
    server.accounts!.store.deleteAccount(id, now);
    d.send({ t: "hello", v: PROTOCOL_VERSION, name: "Somebody" });
    await d.until(() => d.count("welcome") === 2);
    assert.deepEqual({ account: d.last("welcome")?.account, name: d.last("welcome")?.name }, { account: undefined, name: "Somebody" });
    c.close();
    d.close();
  } finally {
    await server.close();
  }
});

test("an account deleted during a queue match does not cost the others their result (match aborted)", async () => {
  const { server, logs } = await startAccountServer({ ...FAST, speed: 1 });
  try {
    const store = server.accounts!.store;
    const ba = new Browser(server);
    const bb = new Browser(server);
    await ba.register();
    await bb.register();
    const a = await ba.connect(server);
    const b = await bb.connect(server);
    a.send({ t: "queue", mode: "2v2" });
    b.send({ t: "queue", mode: "2v2" });
    await a.until(() => a.start !== null && b.start !== null, 15000, "match start");
    assert.equal((await bb.deleteAccount()).status, 200);
    await b.until(() => b.closed, 5000);

    // The other player walks out too: nobody is left, the match is aborted.
    a.send({ t: "leave" });
    await a.until(() => resultOf(a) !== undefined, 5000, "the result of leaving");
    assert.deepEqual({ outcome: resultOf(a)?.outcome, left: resultOf(a)?.left }, { outcome: "loss", left: true });
    assert.deepEqual({ ...(store.db.prepare("SELECT outcome, winner FROM match").get() as object) }, { outcome: "aborted", winner: null });
    assert.equal((store.db.prepare("SELECT COUNT(*) AS n FROM match_player").get() as { n: number }).n, 4);
    const leaver = store.db.prepare("SELECT r.matches, r.losses FROM rating r JOIN account a ON a.id = r.account_id WHERE a.kind = 'player'").get() as { matches: number; losses: number } | undefined;
    assert.deepEqual({ ...leaver }, { matches: 1, losses: 1 }, "the leaver's loss was booked");
    assert.equal(logs.some((l) => l.includes("booking a match failed")), false);
    await sleep(50);
    a.close();
  } finally {
    await server.close();
  }
});
