// End to end: accounts enter a queue, the matchmaker seats them with bots, the server plays the match to a destroyed
// Core and books the result. Everything runs in one process on 127.0.0.1 with a fast clock.
import assert from "node:assert/strict";
import { test } from "node:test";
import { rmSync } from "node:fs";
import type { AccountView, MatchResult, ServerMessage } from "@cyberlane/protocol";
import type { ServerOptions } from "../src/index.ts";
import { Browser, ORIGIN, RP_ID, shortMatchContent, startAccountServer } from "./accountHelpers.ts";
import type { TestClient } from "./helpers.ts";
import { connect, sleep } from "./helpers.ts";

// The match clock runs far ahead of real time, so the processor sets the pace. Measured on this machine, a tick of a
// 2v2 costs about 0.15 ms when run directly and about 5.8 ms under the test runner, so the matches that are played to
// the end are kept short: shortMatchContent() gives the short modes fragile, harmless structures, and somebody
// pushes down the lane. The speed is moderate on purpose: the loop advances up to `2 * speed` ticks in one go, and
// the server must still answer messages in between.
const FAST: ServerOptions = {
  speed: 240,
  seed: 4242,
  queue: { tickMs: 50, statusEveryTicks: 2, rated: true },
  accounts: { rpId: RP_ID, origins: [ORIGIN], matchmaking: { initialWindow: 2.5, windowPerSecond: 0.25, maxWindow: 12.5, botFillAfterMs: 400, repeatBotPenalty: 2 } },
};

/** Waits until the client has received `n` errors; a timeout names the ones it did receive. */
async function errorsOf(c: TestClient, n: number): Promise<string[]> {
  try {
    await c.until(() => c.errors().length >= n, 20000);
  } catch {
    throw new Error(`expected ${n} errors, got ${JSON.stringify(c.errors())}`);
  }
  return c.errors();
}

function resultOf(c: TestClient): MatchResult | undefined {
  return (c.last("result") as Extract<ServerMessage, { t: "result" }> | undefined)?.result;
}

interface RatingRow {
  mu: number;
  sigma: number;
  matches: number;
  wins: number;
  losses: number;
}

test("rated queues are hidden and refused by default while free rooms are available", async () => {
  const { server } = await startAccountServer({ accounts: FAST.accounts });
  try {
    const browser = new Browser(server);
    await browser.register();
    const client = await browser.connect(server);
    assert.ok(server.queue?.queueInfos().every(queue => !queue.ranked));
    client.send({ t: "queue", mode: "1v1" });
    assert.deepEqual(await errorsOf(client, 1), ["unknownMode"]);
    client.send({ t: "create", mode: "1v1", map: "backstreet" });
    await client.until(() => client.room !== null, 5000, "free room");
    assert.equal(client.room?.ranked, false);
  } finally {
    await server.close();
  }
});

test("two accounts and two bots find a 2v2 match, play it to the end, and the ratings move as they should", async () => {
  const contentDir = shortMatchContent();
  const { server, logs } = await startAccountServer({ ...FAST, contentDir });
  try {
    const store = server.accounts!.store;
    const rating = (name: string): RatingRow => store.db.prepare("SELECT r.mu, r.sigma, r.matches, r.wins, r.losses FROM rating r JOIN account a ON a.id = r.account_id WHERE a.display_name = ? AND r.mode = '2v2' AND r.level = 'full'").get(name) as unknown as RatingRow;

    const ba = new Browser(server);
    const bb = new Browser(server);
    await ba.register();
    await bb.register();
    await ba.post("/api/account/name", { name: "Alice" });
    await bb.post("/api/account/name", { name: "Bob" });
    const a = await ba.connect(server);
    const b = await bb.connect(server);
    const outsider = await connect(server.wsUrl, "Outsider");

    a.send({ t: "queue", mode: "2v2" });
    await a.until(() => a.last("queue")?.queue?.mode === "2v2", 5000, "queue status");
    assert.equal(a.last("queue")?.queue?.waiting, 1);
    // A second search, a room, a party while searching: refused.
    a.send({ t: "queue", mode: "1v1" });
    a.send({ t: "create", mode: "1v1", map: "backstreet" });
    await a.until(() => a.errors().length >= 2);
    assert.deepEqual(a.errors(), ["inQueue", "inQueue"]);
    b.send({ t: "queue", mode: "2v2" });

    // Two people for four seats: the matchmaker waits for more, then gives the free seats to bots.
    await Promise.all([
      a.until(() => a.start !== null, 15000, "Alice's match start"),
      b.until(() => b.start !== null, 15000, "Bob's match start"),
    ]);
    assert.equal(a.last("queue")?.queue, null, "the search is over");
    const room = a.room!;
    assert.equal(room.kind, "queue");
    assert.equal(room.ranked, true);
    assert.equal(room.isHost, false);
    assert.equal(room.hostName, "");
    const humans = room.seats.filter((s) => s.human !== null);
    assert.deepEqual(humans.map((s) => s.human?.name).sort(), ["Alice", "Bob"]);
    assert.notEqual(humans[0].team, humans[1].team, "the two players face each other");
    assert.ok(humans.every((s) => s.human?.account === true && s.human?.tier === "Unplaced"));
    assert.equal(room.seats.filter((s) => s.human === null).length, 2, "two bots");
    assert.equal(new Set(room.seats.filter((s) => s.human === null).map((s) => s.team)).size, 2, "one bot per team");
    const aTeam = a.start!.team;
    assert.notEqual(aTeam, b.start!.team);
    assert.deepEqual(a.start!.roster.map((r) => r.name).filter((n) => !n.endsWith(" bot")).sort(), ["Alice", "Bob"]);

    // A queue room is not a lobby: no seat changes, no restart, and nobody else gets in.
    a.send({ t: "seat", seat: null });
    a.send({ t: "start" });
    a.send({ t: "config", mode: "1v1", map: "backstreet" });
    assert.deepEqual((await errorsOf(a, 5)).slice(2), ["queueRoom", "queueRoom", "queueRoom"]);
    outsider.send({ t: "join", code: room.code });
    assert.deepEqual(await errorsOf(outsider, 1), ["unknownRoom"]);
    outsider.close();

    // The server plays. Alice plays too, through the same command path as any client: she attack-moves down the
    // lane to the enemy Core, again and again (an order is lost when she dies). Bob stands in his base. Who wins
    // is up to the match; the checks below hold for either result.
    const enemyCore = a.start!.map.structures.find((s) => s.kind === "core" && s.team !== aTeam)!;
    const push = setInterval(() => {
      if (resultOf(a) === undefined) a.cmd({ type: "attackMove", x: enemyCore.x, y: enemyCore.y });
    }, 250);
    try {
      // Each waiter wakes on its own socket. Either client can receive the last message of the match.
      await Promise.all([
        a.until(() => resultOf(a) !== undefined, 400000, "Alice's match result"),
        b.until(() => resultOf(b) !== undefined, 400000, "Bob's match result"),
      ]);
    } finally {
      clearInterval(push);
    }
    assert.ok(a.count("ack") > 0, "Alice's commands were accepted");
    const ra = resultOf(a)!;
    const rb = resultOf(b)!;
    const winner = a.room?.lastWinner;
    assert.ok(winner === "A" || winner === "B", `the match has a winner (${winner})`);
    assert.equal(ra.outcome, winner === aTeam ? "win" : "loss");
    assert.equal(rb.outcome, winner === aTeam ? "loss" : "win");
    assert.deepEqual({ mode: ra.mode, ranked: ra.ranked, left: ra.left, before: ra.tierBefore, after: ra.tierAfter }, { mode: "2v2", ranked: true, left: false, before: "Unplaced", after: "Unplaced" });

    // The ratings in the database: the winner up, the loser down by the same amount, both more certain than before.
    const [won, lost] = winner === aTeam ? [rating("Alice"), rating("Bob")] : [rating("Bob"), rating("Alice")];
    assert.ok(won.mu > 25 && lost.mu < 25, `winner ${won.mu.toFixed(2)}, loser ${lost.mu.toFixed(2)}`);
    assert.ok(Math.abs(won.mu - 25 - (25 - lost.mu)) < 1e-9, "four equal ratings at the start: gain equals loss");
    assert.ok(won.sigma < 25 / 3 && lost.sigma < 25 / 3);
    assert.deepEqual([won.matches, won.wins, won.losses, lost.matches, lost.wins, lost.losses], [1, 1, 0, 1, 0, 1]);
    // The bots carry ratings too, and they moved with their teams.
    const bots = store.db.prepare("SELECT a.id, r.mu, r.matches FROM rating r JOIN account a ON a.id = r.account_id WHERE a.kind = 'bot' AND r.mode = '2v2' ORDER BY r.mu").all() as { id: string; mu: number; matches: number }[];
    assert.equal(bots.length, 2);
    assert.ok(bots[0].mu < 25 && bots[1].mu > 25);
    assert.ok(Math.abs(bots[1].mu - won.mu) < 1e-9, "a bot is rated like the player it won with");

    // The history: one finished match, booked once.
    const matches = store.db.prepare("SELECT mode, level, ranked, outcome, winner, duration_s FROM match").all() as Record<string, unknown>[];
    assert.equal(matches.length, 1);
    assert.deepEqual({ ...matches[0], duration_s: 0 }, { mode: "2v2", level: "full", ranked: 1, outcome: "finished", winner, duration_s: 0 });
    assert.ok(Number(matches[0].duration_s) > 30, "a real match was played");
    const seats = store.db.prepare("SELECT team, is_bot, result, left_early FROM match_player ORDER BY seat").all() as { team: string; is_bot: number; result: string; left_early: number }[];
    assert.equal(seats.length, 4);
    for (const s of seats) assert.equal(s.result, s.team === winner ? "win" : "loss");

    // What the account overview shows: a tier, not a number.
    const view = (await ba.get("/api/account")).body as unknown as AccountView;
    assert.deepEqual(view.ratings, [{ mode: "2v2", level: "full", ranked: true, tier: "Unplaced", matches: 1, wins: ra.outcome === "win" ? 1 : 0, losses: ra.outcome === "win" ? 0 : 1, draws: 0 }]);
    assert.equal(view.history.length, 1);
    assert.equal(view.history[0].result, ra.outcome);
    assert.equal(JSON.stringify(view).includes("mu"), false);
    // The ladder exists for the ranked mode and lists nobody before the placement matches are played.
    const ladder = await ba.get("/api/ladder?mode=2v2");
    assert.equal(ladder.status, 200);
    assert.deepEqual(ladder.body, { mode: "2v2", entries: [] });
    assert.equal((await ba.get("/api/ladder?mode=4v4-human")).status, 404, "no ladder for a level that is not ranked");
    assert.equal((await ba.get("/api/ladder?mode=nope")).status, 404);

    // After the match the room is over: it cannot be restarted, and leaving closes it.
    a.send({ t: "leave" });
    b.send({ t: "leave" });
    await a.until(() => a.room === null);
    await b.until(() => b.room === null);
    await sleep(50);
    assert.equal(server.rooms().length, 0);
    assert.ok(logs.some((l) => l.startsWith("matchmaker: 2v2")), "the matchmaker logs the match it made");
    assert.equal(logs.join("\n").includes("Alice"), false, "and no player name with it");
    a.close();
    b.close();
  } finally {
    await server.close();
    rmSync(contentDir, { recursive: true, force: true });
  }
});

test("an invited group stays on one team; who leaves is rated as a loser, who stays on the result", async () => {
  const contentDir = shortMatchContent();
  const { server } = await startAccountServer({ ...FAST, contentDir });
  try {
    const store = server.accounts!.store;
    const mu = (name: string): number => (store.db.prepare("SELECT r.mu FROM rating r JOIN account a ON a.id = r.account_id WHERE a.display_name = ? AND r.mode = '2v2'").get(name) as { mu: number }).mu;
    const bl = new Browser(server);
    const bm = new Browser(server);
    await bl.register();
    await bm.register();
    await bl.post("/api/account/name", { name: "Leader" });
    await bm.post("/api/account/name", { name: "Member" });
    const leader = await bl.connect(server);
    const member = await bm.connect(server);

    leader.send({ t: "party", op: "create" });
    await leader.until(() => leader.last("party")?.party != null, 5000, "party");
    const code = leader.last("party")!.party!.code;
    assert.match(code, /^[A-Z]{6}$/);
    member.send({ t: "party", op: "join", code: "ZZZZZZ" });
    await member.until(() => member.errors().length > 0);
    assert.deepEqual(member.errors(), ["unknownParty"]);
    member.send({ t: "party", op: "join", code: code.toLowerCase() });
    await member.until(() => member.last("party")?.party?.members.length === 2, 5000, "joined");
    await leader.until(() => leader.last("party")?.party?.members.length === 2);
    assert.deepEqual(leader.last("party")!.party, { code, members: [{ name: "Leader", leader: true }, { name: "Member", leader: false }], isLeader: true });
    assert.equal(member.last("party")!.party!.isLeader, false);

    // Only the leader queues, and only for a mode whose teams hold the whole group.
    member.send({ t: "queue", mode: "2v2" });
    leader.send({ t: "queue", mode: "1v1" });
    await member.until(() => member.errors().length > 1);
    await leader.until(() => leader.errors().length > 0);
    assert.equal(member.errors()[1], "notLeader");
    assert.deepEqual(leader.errors(), ["partyTooLarge"]);
    leader.send({ t: "queue", mode: "2v2" });
    await member.until(() => member.last("queue")?.queue?.mode === "2v2", 5000, "the member is told about the search");
    assert.equal(member.last("queue")?.queue?.waiting, 2);

    await Promise.all([
      leader.until(() => leader.start !== null, 15000, "the leader's match start"),
      member.until(() => member.start !== null, 15000, "the member's match start"),
    ]);
    assert.equal(leader.start!.team, member.start!.team, "the group plays on one team");
    const team = leader.start!.team;
    const others = leader.room!.seats.filter((s) => s.team !== team);
    assert.ok(others.every((s) => s.human === null), "against two bots");

    // The leader walks out of the running match. The member stays to the end.
    leader.send({ t: "leave" });
    await leader.until(() => leader.room === null);
    await member.until(() => resultOf(member) !== undefined, 240000, "the result");
    await leader.until(() => resultOf(leader) !== undefined, 5000, "the leaver is told too");
    const winner = member.room?.lastWinner;
    const rl = resultOf(leader)!;
    const rm = resultOf(member)!;
    assert.deepEqual({ outcome: rl.outcome, left: rl.left }, { outcome: "loss", left: true }, "the leaver gets a loss whatever happened");
    assert.deepEqual({ outcome: rm.outcome, left: rm.left }, { outcome: winner === team ? "win" : "loss", left: false });
    assert.ok(mu("Leader") < 25);
    if (winner === team) assert.ok(mu("Member") > 25, "the one who stayed and won gains");
    else assert.ok(Math.abs(mu("Member") - mu("Leader")) < 1e-9, "both lost the same match");
    const row = store.db.prepare("SELECT p.left_early, p.result FROM match_player p JOIN account a ON a.id = p.account_id WHERE a.display_name = 'Leader'").get() as { left_early: number; result: string };
    assert.deepEqual({ ...row }, { left_early: 1, result: "loss" });
    leader.close();
    member.close();
  } finally {
    await server.close();
    rmSync(contentDir, { recursive: true, force: true });
  }
});

test("an abandoned match is aborted: the one who left is rated as a loser, nobody else is touched; searching ends with the connection", async () => {
  const { server } = await startAccountServer({ ...FAST, speed: 1 });
  try {
    const store = server.accounts!.store;
    const browser = new Browser(server);
    await browser.register();
    await browser.post("/api/account/name", { name: "Quitter" });
    let c = await browser.connect(server);

    // Searching and stopping.
    c.send({ t: "unqueue" });
    await c.until(() => c.errors().length > 0);
    assert.deepEqual(c.errors(), ["notQueued"]);
    c.send({ t: "queue", mode: "nope" });
    await c.until(() => c.errors().length > 1);
    assert.equal(c.errors()[1], "unknownMode");
    c.send({ t: "queue", mode: "4v4" });
    await c.until(() => c.last("queue")?.queue?.mode === "4v4");
    assert.equal(server.queue!.waiting("4v4"), 1);
    c.send({ t: "unqueue" });
    await c.until(() => c.last("queue")?.queue === null);
    assert.equal(server.queue!.waiting("4v4"), 0);
    // A dropped connection takes the search with it.
    c.send({ t: "queue", mode: "4v4" });
    await c.until(() => c.last("queue")?.queue?.mode === "4v4");
    c.ws.terminate();
    await c.until(() => c.closed);
    await sleep(100);
    assert.equal(server.queue!.waiting("4v4"), 0);

    // A 1v1 against a bot, in real time. The connection drops and a new one (new ticket) gets the seat back.
    c = await browser.connect(server);
    // The Operative for a queue match is chosen before the search (the match starts the moment it is found).
    c.send({ t: "figure", figure: "oma" });
    c.send({ t: "queue", mode: "1v1" });
    await c.until(() => c.start !== null, 15000, "match start");
    const seat = c.start!.seat;
    assert.equal(c.start!.roster[seat].figure, "oma", "the figure chosen outside a room goes along into the queue match");
    assert.notEqual(c.start!.roster[1 - seat].figure, "oma", "and the bot takes another one");
    const refusals = c.errors().length;
    c.send({ t: "figure", figure: "lux" });
    await c.until(() => c.errors().length > refusals);
    assert.equal(c.errors()[refusals], "notInLobby", "it cannot be changed once the match runs");
    assert.equal(c.room!.seats.filter((s) => s.human === null).length, 1);
    c.ws.terminate();
    await c.until(() => c.closed);
    c = await browser.connect(server);
    await c.until(() => c.start !== null && c.room !== null, 5000, "the seat again after reconnecting");
    assert.equal(c.start!.seat, seat);
    assert.equal(c.room!.you, seat);
    await c.until(() => c.views.length > 0, 5000, "views again");

    // Then the player walks out. Nobody is left, the match is aborted and booked as such.
    c.send({ t: "leave" });
    await c.until(() => resultOf(c) !== undefined, 5000, "the result of leaving");
    assert.deepEqual(resultOf(c), { mode: "1v1", ranked: true, outcome: "loss", left: true, tierBefore: "Unplaced", tierAfter: "Unplaced" });
    const match = store.db.prepare("SELECT outcome, winner FROM match").get() as Record<string, unknown>;
    assert.deepEqual({ ...match }, { outcome: "aborted", winner: null });
    const quitter = store.db.prepare("SELECT r.mu, r.matches, r.losses FROM rating r JOIN account a ON a.id = r.account_id WHERE a.kind = 'player'").get() as { mu: number; matches: number; losses: number };
    assert.ok(quitter.mu < 25);
    assert.deepEqual([quitter.matches, quitter.losses], [1, 1]);
    assert.equal((store.db.prepare("SELECT COUNT(*) AS n FROM rating r JOIN account a ON a.id = r.account_id WHERE a.kind = 'bot'").get() as { n: number }).n, 0, "the bot gains nothing from an aborted match");
    assert.equal(server.rooms().length, 0);

    // A server that stops in the middle of a match books it as aborted and changes no rating.
    const starts = c.count("start");
    c.send({ t: "queue", mode: "1v1" });
    await c.until(() => c.count("start") > starts, 15000, "second match start");
    const before = store.db.prepare("SELECT r.mu FROM rating r JOIN account a ON a.id = r.account_id WHERE a.kind = 'player'").get() as { mu: number };
    const db = store.db;
    let afterStop: { mu: number } | undefined;
    let aborted = 0;
    const origClose = server.accounts!.close.bind(server.accounts);
    server.accounts!.close = () => {
      // Read just before the database closes: what the shutdown booked.
      afterStop = db.prepare("SELECT r.mu FROM rating r JOIN account a ON a.id = r.account_id WHERE a.kind = 'player'").get() as { mu: number };
      aborted = (db.prepare("SELECT COUNT(*) AS n FROM match WHERE outcome = 'aborted'").get() as { n: number }).n;
      origClose();
    };
    await server.close();
    assert.equal(aborted, 2);
    assert.equal(afterStop?.mu, before.mu);
  } finally {
    await server.close();
  }
});
