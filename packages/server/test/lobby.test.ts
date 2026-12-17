import assert from "node:assert/strict";
import { test } from "node:test";
import { FIGURES } from "@cyberlane/protocol";
import { startServer } from "../src/index.ts";
import { connect, sleep } from "./helpers.ts";

const quiet = (): void => {};

test("lobby: create, join by code, seats, host rights, mode change, start with bots on free seats", async () => {
  const server = await startServer({ port: 0, log: quiet, speed: 5 });
  try {
    const a = await connect(server.wsUrl, "  Alice\u0007 ");
    const welcome = a.last("welcome");
    assert.equal(welcome?.name, "Alice");
    assert.ok(welcome?.modes.some((m) => m.id === "4v4" && m.maps.includes("district")));

    a.send({ t: "create", mode: "1v1", map: "backstreet" });
    await a.until(() => a.room !== null, 5000, "room");
    const code = a.room?.code ?? "";
    assert.match(code, /^[A-Z]{4}$/);
    assert.equal(a.room?.isHost, true);
    assert.equal(a.room?.you, 0, "the creator sits down on the first seat");
    assert.equal(a.room?.seats.length, 2);

    const b = await connect(server.wsUrl, "Bob");
    b.send({ t: "join", code: code.toLowerCase() });
    await b.until(() => b.room !== null, 5000, "join");
    assert.equal(b.room?.you, 1, "a joiner takes a free seat on the emptier team");
    assert.equal(b.room?.isHost, false);
    await a.until(() => a.room?.seats[1].human?.name === "Bob", 5000, "host sees Bob");

    b.send({ t: "seat", seat: 0 });
    await b.until(() => b.errors().includes("seatTaken"), 5000, "seatTaken");
    b.send({ t: "start" });
    await b.until(() => b.errors().includes("notHost"), 5000, "notHost");
    b.send({ t: "config", mode: "4v4", map: "district" });
    await b.until(() => b.errors().filter((e) => e === "notHost").length === 2, 5000, "notHost for config");

    a.send({ t: "config", mode: "4v4", map: "backstreet" });
    await a.until(() => a.errors().includes("unknownMap"), 5000, "unknownMap");
    a.send({ t: "config", mode: "9v9", map: "district" });
    await a.until(() => a.errors().includes("unknownMode"), 5000, "unknownMode");
    a.send({ t: "config", mode: "constructor", map: "district" });
    await a.until(() => a.errors().filter((e) => e === "unknownMode").length === 2, 5000, "prototype names are not modes");

    a.send({ t: "config", mode: "4v4", map: "district" });
    await a.until(() => a.room?.mode === "4v4" && a.room.seats.length === 8, 5000, "4v4");
    await b.until(() => b.room?.mode === "4v4", 5000, "b sees 4v4");
    assert.ok(a.room?.you !== null && b.room?.you !== null, "both keep a seat after the change");

    b.send({ t: "seat", seat: 6 });
    await b.until(() => b.room?.you === 6, 5000, "seat 6");
    b.send({ t: "seat", seat: 8 });
    await b.until(() => b.errors().includes("badSeat"), 5000, "badSeat");

    const c = await connect(server.wsUrl, "Carol");
    c.send({ t: "join", code: "ZZZZ" === code ? "YYYY" : "ZZZZ" });
    await c.until(() => c.errors().includes("unknownRoom"), 5000, "unknownRoom");

    a.send({ t: "start" });
    await a.until(() => a.start !== null, 5000, "start");
    await b.until(() => b.start !== null, 5000, "start for b");
    assert.equal(a.room?.state, "running");
    const start = a.start;
    assert.ok(start);
    assert.equal(start.seat, a.room?.you);
    assert.equal(start.windowTicks, 3);
    assert.equal(start.map.id, "district");
    assert.equal(start.roster.length, 8);
    assert.equal(start.roster.filter((r) => r.bot === null).length, 2);
    assert.equal(start.roster[6].name, "Bob");
    assert.ok(!JSON.stringify(start).includes('"seed"'), "the match seed (bot personas) is not public");
    await a.until(() => a.views.length >= 3, 5000, "views");
    assert.equal(a.views[0].seat, start.seat);

    a.send({ t: "seat", seat: 3 });
    await a.until(() => a.errors().includes("notInLobby"), 5000, "no seat changes during a match");

    c.close();
    a.close();
    b.close();
    await sleep(50);
  } finally {
    await server.close();
  }
});

test("lobby: the host leaving hands the room on; the last member leaving closes it and its match", async () => {
  const server = await startServer({ port: 0, log: quiet, speed: 5 });
  try {
    const a = await connect(server.wsUrl, "A");
    a.send({ t: "create", mode: "2v2", map: "backstreet" });
    await a.until(() => a.room !== null);
    const b = await connect(server.wsUrl, "B");
    b.send({ t: "join", code: a.room?.code });
    await b.until(() => b.room !== null);
    a.send({ t: "leave" });
    await a.until(() => a.last("lobby") !== undefined, 5000, "a in no room");
    await b.until(() => b.room?.isHost === true, 5000, "b is host now");
    b.send({ t: "start" });
    await b.until(() => b.views.length > 2, 5000, "b plays");
    assert.equal(server.rooms().length, 1);
    const match = server.rooms()[0].match;
    assert.ok(match?.running);
    b.send({ t: "leave" });
    await b.until(() => b.last("lobby") !== undefined, 5000, "b in no room");
    await sleep(20);
    assert.equal(server.rooms().length, 0);
    assert.equal(match?.running, false);
    assert.equal(match?.aborted, true);
    a.close();
    b.close();
  } finally {
    await server.close();
  }
});

test("lobby: figure choice per seat, bots in rotation, the same figure twice, invalid values refused", async () => {
  const server = await startServer({ port: 0, log: quiet, speed: 5 });
  try {
    const a = await connect(server.wsUrl, "A");
    a.send({ t: "create", mode: "4v4", map: "district" });
    await a.until(() => a.room !== null, 5000, "room");
    // Before anyone chooses: every seat has a figure, all different, in the order of FIGURES.
    assert.deepEqual(
      a.room?.seats.map((s) => s.figure),
      FIGURES.slice(0, 8),
    );
    a.send({ t: "figure", figure: "oma" });
    await a.until(() => a.room?.seats[0].figure === "oma", 5000, "a plays OMA");
    // The free seats take the rotation without OMA.
    assert.deepEqual(
      a.room?.seats.slice(1).map((s) => s.figure),
      FIGURES.filter((f) => f !== "oma").slice(0, 7),
    );
    const b = await connect(server.wsUrl, "B");
    b.send({ t: "join", code: a.room?.code });
    await b.until(() => b.room !== null, 5000, "b joins");
    b.send({ t: "figure", figure: "oma" });
    const bSeat = (): number => b.room?.you ?? -1;
    await b.until(() => b.room?.seats[bSeat()]?.figure === "oma", 5000, "b plays OMA too");
    assert.equal(b.room?.seats[0].figure, "oma", "two players may play the same figure");
    // The figure follows the player to another seat.
    b.send({ t: "seat", seat: 7 });
    await b.until(() => b.room?.you === 7 && b.room.seats[7].figure === "oma", 5000, "figure moves with the seat");
    // Invalid values are refused by the validator and change nothing.
    for (const bad of ["LUX", "ledger", "constructor", "", 3, null]) b.send({ t: "figure", figure: bad });
    await b.until(() => b.errors().filter((e) => e === "badMessage").length === 6, 5000, "six refusals");
    assert.equal(b.room?.seats[7].figure, "oma");
    // The roster of the match carries the figures; no changes while it runs.
    a.send({ t: "start" });
    await a.until(() => a.start !== null, 5000, "start");
    const roster = a.start?.roster ?? [];
    assert.equal(roster[0].figure, "oma");
    assert.equal(roster[7].figure, "oma");
    assert.equal(new Set(roster.slice(1, 7).map((r) => r.figure)).size, 6, "bots differ from each other");
    assert.ok(roster.slice(1, 7).every((r) => r.figure !== "oma"), "bots differ from the humans");
    a.send({ t: "figure", figure: "lux" });
    await a.until(() => a.errors().includes("notInLobby"), 5000, "no figure changes during a match");
    assert.equal(a.room?.seats[0].figure, "oma");
    a.close();
    b.close();
    await sleep(50);
  } finally {
    await server.close();
  }
});

test("automation level: a free room allows scripts by default, the host sets the level, claims above it are refused, the start fixes both", async () => {
  const server = await startServer({ port: 0, log: quiet, speed: 5 });
  try {
    const hash = (c: string): string => c.repeat(64);
    const a = await connect(server.wsUrl, "Alice");
    a.send({ t: "create", mode: "4v4", map: "district" });
    await a.until(() => a.room !== null, 5000, "room");
    assert.equal(a.room?.automation, "full", "a free room of a scripted mode permits every script");
    const b = await connect(server.wsUrl, "Bob");
    // A claim made before entering a room goes along, like the figure.
    b.send({ t: "script", script: { name: "bot-needle", level: "full", hash: hash("a") } });
    b.send({ t: "join", code: a.room?.code ?? "" });
    await b.until(() => b.room !== null, 5000, "b joins");
    const seatOf = (c: typeof a): number => c.room?.you ?? -1;
    await a.until(() => a.room?.seats[seatOf(b)]?.human?.script?.name === "bot-needle", 5000, "the room shows Bob's claim to everybody");
    assert.deepEqual(a.room?.seats[seatOf(b)].human?.script, { name: "bot-needle", level: "full", hash: hash("a") });
    assert.equal(a.room?.seats[seatOf(a)].human?.script, undefined, "no claim, nothing shown");

    // Only the host sets the level.
    b.send({ t: "config", mode: "4v4", map: "district", automation: "human" });
    await b.until(() => b.errors().includes("notHost"), 5000, "notHost");
    a.send({ t: "config", mode: "4v4", map: "district", automation: "noMovement" });
    await b.until(() => b.room?.automation === "noMovement", 5000, "level noMovement");
    assert.equal(b.room?.seats[seatOf(b)].human?.script, undefined, "a claim above the new level is no longer shown");

    // A claim above the level is refused and dropped; one within it is shown.
    b.send({ t: "script", script: { name: "bot-needle", level: "full", hash: hash("a") } });
    await b.until(() => b.errors().includes("scriptLevel"), 5000, "scriptLevel");
    b.send({ t: "script", script: { name: "assist-orbwalk", level: "noMovement", hash: hash("b") } });
    await a.until(() => a.room?.seats[seatOf(b)]?.human?.script?.name === "assist-orbwalk", 5000, "claim within the level");
    a.send({ t: "script", script: { name: "assist-shop", level: "base", hash: hash("c") } });
    await a.until(() => a.room?.seats[seatOf(a)]?.human?.script?.level === "base", 5000, "a lower level fits too");
    a.send({ t: "script", script: null });
    await a.until(() => a.room?.seats[seatOf(a)]?.human?.script === undefined, 5000, "withdrawn");

    // Malformed claims never reach the room.
    const bad = [{ name: "Bot", level: "full", hash: hash("a") }, { name: "x", level: "human", hash: hash("a") }, { name: "x", level: "full", hash: "abc" }, { name: "x", level: "full", hash: hash("a"), extra: 1 }, "x"];
    for (const script of bad) b.send({ t: "script", script });
    await b.until(() => b.errors().filter((e) => e === "badMessage").length === bad.length, 5000, "malformed claims");
    assert.equal(b.room?.seats[seatOf(b)].human?.script?.name, "assist-orbwalk");

    // In the human level nothing may be claimed; a mode change without a level brings the mode's own.
    a.send({ t: "config", mode: "4v4-human", map: "district" });
    await a.until(() => a.room?.mode === "4v4-human", 5000, "human mode");
    assert.equal(a.room?.automation, "human", "the human mode starts at the human level");
    b.send({ t: "script", script: { name: "assist-shop", level: "base", hash: hash("c") } });
    await b.until(() => b.errors().filter((e) => e === "scriptLevel").length === 2, 5000, "no script at the human level");
    a.send({ t: "config", mode: "4v4", map: "district" });
    await a.until(() => a.room?.mode === "4v4" && a.room.automation === "full", 5000, "back to full with the mode");
    a.send({ t: "config", mode: "4v4", map: "district", automation: "noMovement" });
    await a.until(() => a.room?.automation === "noMovement", 5000, "noMovement again");
    b.send({ t: "script", script: { name: "assist-orbwalk", level: "noMovement", hash: hash("b") } });
    await a.until(() => a.room?.seats[seatOf(b)]?.human?.script?.name === "assist-orbwalk", 5000, "claim again");

    // The start fixes level and claims: the match says them, and nothing changes while it runs.
    const bSeat = seatOf(b);
    a.send({ t: "start" });
    await a.until(() => a.start !== null, 5000, "start");
    await b.until(() => b.start !== null, 5000, "start for b");
    assert.equal(a.start?.automation, "noMovement");
    assert.deepEqual(a.start?.roster[bSeat].script, { name: "assist-orbwalk", level: "noMovement", hash: hash("b") });
    assert.equal(a.start?.roster[seatOf(a)].script, undefined);
    b.send({ t: "script", script: null });
    await b.until(() => b.errors().includes("notInLobby"), 5000, "no claim changes during a match");
    a.send({ t: "config", mode: "4v4", map: "district", automation: "full" });
    await a.until(() => a.errors().includes("notInLobby"), 5000, "no level change during a match");
    assert.equal(a.room?.automation, "noMovement");
    assert.equal(a.room?.seats[bSeat].human?.script?.name, "assist-orbwalk");

    // A room made with a level keeps it.
    const c = await connect(server.wsUrl, "Carol");
    c.send({ t: "create", mode: "1v1", map: "backstreet", automation: "base" });
    await c.until(() => c.room !== null, 5000, "room with a level");
    assert.equal(c.room?.automation, "base");
    a.close();
    b.close();
    c.close();
    await sleep(50);
  } finally {
    await server.close();
  }
});
