// A broken or hostile client: garbage, oversized frames, binary frames, made-up fields and handles, floods. The
// server must answer with errors or close that one connection, keep every other client playing, and keep a log
// that still replays.
import assert from "node:assert/strict";
import { mkdtempSync, readdirSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";
import { loadContent, parseLog, replayMatch } from "@cyberlane/league";
import { MAX_CLIENT_MESSAGE_BYTES, PROTOCOL_VERSION } from "@cyberlane/protocol";
import { startServer } from "../src/index.ts";
import { connect, sleep, TestClient } from "./helpers.ts";

const quiet = (): void => {};

test("robustness: garbage before and after hello gets errors, never a crash", async () => {
  const server = await startServer({ port: 0, log: quiet });
  try {
    const c = new TestClient(server.wsUrl);
    await c.opened();
    c.send({ t: "join", code: "ABCD" });
    c.sendRaw("{not json");
    c.sendRaw(Buffer.from([0, 1, 2, 3]), true);
    c.sendRaw("x".repeat(MAX_CLIENT_MESSAGE_BYTES + 10));
    c.send({ t: "hello", v: 99, name: "x" });
    await c.until(() => c.errors().length >= 5, 5000, "five errors");
    assert.deepEqual(c.errors().slice(0, 5), ["helloFirst", "badJson", "binary", "tooLarge", "version"]);
    c.send({ t: "hello", v: PROTOCOL_VERSION, name: "<img src=x onerror=alert(1)>" + String.fromCharCode(0, 0x202e) });
    await c.until(() => c.token !== "");
    assert.equal(c.last("welcome")?.name, "<img src=x onerr", "names are cut and stripped; the client renders them as text");
    const hostile: unknown[] = [
      { t: "hello", v: PROTOCOL_VERSION, name: "again" },
      { t: "cmd", n: 1, cmd: { type: "stop" } },
      { t: "start" },
      { t: "seat", seat: 1 },
      { t: "config", mode: "1v1", map: "backstreet" },
      { t: "create", mode: "__proto__", map: "district" },
      { t: "create", mode: "constructor", map: "district" },
      { t: "create", mode: "4v4", map: "constructor" },
      { t: "join", code: "AAAA" },
      { t: "ping", c: 1, extra: true },
      [1, 2, 3],
      "hello",
      null,
    ];
    for (const m of hostile) c.sendRaw(JSON.stringify(m));
    c.sendRaw("[".repeat(2000) + "]".repeat(2000));
    c.send({ t: "ping", c: 5 });
    await c.until(() => c.last("pong") !== undefined, 5000, "pong after the garbage");
    assert.equal(c.closed, false, "the connection survives bad messages");
    for (const code of ["badMessage", "notInRoom", "unknownMode", "unknownMap", "unknownRoom"]) assert.ok(c.errors().includes(code), code);
    assert.equal(server.rooms().length, 0);
    for (const r of c.received) assert.ok(r.msg.t !== "error" || !/\.ts:\d|\n\s+at /.test(r.raw), "no stack traces in errors");

    const big = new TestClient(server.wsUrl);
    await big.opened();
    big.sendRaw("y".repeat(64 * 1024));
    await big.until(() => big.closed, 5000, "an oversized frame closes the connection");
    assert.equal(big.closeCode, 1009);
    c.send({ t: "ping", c: 6 });
    await c.until(() => c.received.some((r) => r.msg.t === "pong" && r.msg.c === 6), 5000, "others are unaffected");
    c.close();
  } finally {
    await server.close();
  }
});

test("robustness: hostile commands and floods in a running match; the match, the other client and the log are fine", async () => {
  const logDir = mkdtempSync(join(tmpdir(), "cyberlane-robust-"));
  const server = await startServer({ port: 0, log: quiet, speed: 3, logDir, limits: { maxDrops: 300, reconnectGraceMs: 300 } });
  try {
    const good = await connect(server.wsUrl, "Good");
    good.send({ t: "create", mode: "2v2", map: "backstreet" });
    await good.until(() => good.room !== null);
    const evil = await connect(server.wsUrl, "Evil");
    evil.send({ t: "join", code: good.room?.code });
    await evil.until(() => evil.room?.you !== null && evil.room !== null);
    good.send({ t: "start" });
    await evil.until(() => evil.views.length > 2, 5000, "evil plays");

    const bad: unknown[] = [
      { type: "move", x: "1", y: 2 },
      { type: "move", x: 1e300, y: 2 },
      { type: "attack", target: -1 },
      { type: "attack", target: 1.5 },
      { type: "commit", build: { augments: JSON.parse('{"__proto__": {"polluted": 1}}') } },
      { type: "commit", build: { augments: { weapon: 1e9 } } },
      { type: "commit", build: "everything" },
      { type: "teleport", x: 0, y: 0 },
      { type: "stop", seat: 0 },
    ];
    for (const cmd of bad) evil.send({ t: "cmd", n: 1, cmd });
    // Well-formed but against the rules: the core refuses them with the same reason a missing target gets.
    evil.cmd({ type: "attack", target: 2147483647 });
    evil.cmd({ type: "attack", target: evil.view?.self.id ?? 1 });
    evil.cmd({ type: "commit", build: { augments: { weapon: 30, integrity: 30 } } });
    evil.cmd({ type: "commit", build: { augments: { godMode: 1 } } });
    await evil.until(() => evil.errors().filter((e) => e === "badCommand").length >= bad.length, 5000, "badCommand errors");
    assert.equal(({} as Record<string, unknown>).polluted, undefined, "no prototype pollution");
    // Per window only the latest action and the latest transaction take effect: the attack on oneself and the
    // unknown Augment are the ones the core refuses.
    const reasons = (): string[] => evil.views.flatMap((v) => v.events.flatMap((e) => (e.type === "rejected" ? [e.reason] : [])));
    await evil.until(() => reasons().includes("self") && reasons().includes("unknownAugment"), 5000, "rule refusals arrive as rejected events");

    // Flood: far more commands than a window takes and far more messages than the rate allows.
    for (let i = 0; i < 2000; i++) evil.send({ t: "cmd", n: 100 + i, cmd: { type: "move", x: 40 + (i % 50), y: 42 } });
    await evil.until(() => evil.closed, 10000, "the flooding connection is closed");
    assert.equal(evil.closeCode, 1008);
    assert.ok(evil.errors().includes("rateLimited"));
    const acked = evil.count("ack");
    assert.ok(acked < 200, `only a bounded number of commands reached the match (${acked})`);

    const match = server.rooms()[0].match;
    assert.ok(match?.running, "the match goes on");
    const before = good.views.length;
    await good.until(() => good.views.length > before + 5, 5000, "the other client keeps getting views");
    const n = good.cmd({ type: "move", x: 50, y: 42 });
    await good.until(() => good.received.some((r) => r.msg.t === "ack" && r.msg.n === n), 5000, "and its commands still work");
    assert.ok(
      !good.views.concat(evil.views).some((v) => v.events.some((e) => e.type === "rejected" && e.reason === "tooManyCommands")),
      "the server's own limit keeps the core's buffer from overflowing",
    );
    // The closed connection's session waits out its reconnect grace, then the last member leaves and the room
    // with its match closes.
    await good.until(() => good.room?.seats.every((s) => s.human?.name !== "Evil") === true, 5000, "evil's session expires");
    good.send({ t: "leave" });
    await good.until(() => good.last("lobby") !== undefined);
    await sleep(20);
    assert.equal(server.rooms().length, 0);
    const files = readdirSync(logDir);
    assert.equal(files.length, 1);
    const replay = replayMatch(loadContent("backstreet", "2v2"), parseLog(readFileSync(join(logDir, files[0]), "utf8")));
    assert.deepEqual(replay.problems, [], "the log of the abused match replays exactly");
    good.close();
  } finally {
    await server.close();
    rmSync(logDir, { recursive: true, force: true });
  }
});

test("robustness: connection and room limits hold", async () => {
  const server = await startServer({ port: 0, log: quiet, limits: { maxConnections: 3, maxRooms: 1, maxMembersPerRoom: 2 } });
  try {
    const a = await connect(server.wsUrl, "a");
    const b = await connect(server.wsUrl, "b");
    const c = await connect(server.wsUrl, "c");
    const d = new TestClient(server.wsUrl);
    await d.until(() => d.closed, 5000, "fourth connection refused");
    a.send({ t: "create", mode: "1v1", map: "backstreet" });
    await a.until(() => a.room !== null);
    b.send({ t: "create", mode: "1v1", map: "backstreet" });
    await b.until(() => b.errors().includes("serverFull"), 5000, "room limit");
    b.send({ t: "join", code: a.room?.code });
    await b.until(() => b.room !== null);
    c.send({ t: "join", code: a.room?.code });
    await c.until(() => c.errors().includes("roomFull"), 5000, "member limit");
    a.close();
    b.close();
    c.close();
  } finally {
    await server.close();
  }
});
