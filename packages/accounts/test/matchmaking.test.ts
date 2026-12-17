// The matchmaker at staged queues.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { BotCandidate, ProposedMatch, QueueTicket } from "../src/index.ts";
import { addressGroup, DEFAULT_MATCHMAKING, findMatches, RateLimiter, searchWindow } from "../src/index.ts";

const T0 = 1_000_000;

function solo(id: string, mu: number, waitedSeconds = 0, sigma = 2): QueueTicket {
  return { id, members: [{ key: id, rating: { mu, sigma } }], since: T0 - waitedSeconds * 1000 };
}

function group(id: string, mus: number[], waitedSeconds = 0): QueueTicket {
  return { id, members: mus.map((mu, i) => ({ key: `${id}.${i}`, rating: { mu, sigma: 2 } })), since: T0 - waitedSeconds * 1000 };
}

const BOTS: BotCandidate[] = [
  { key: "bot:laner", rating: { mu: 18, sigma: 1.5 } },
  { key: "bot:denier", rating: { mu: 22, sigma: 1.5 } },
  { key: "bot:poke", rating: { mu: 26, sigma: 1.5 } },
  { key: "bot:tank", rating: { mu: 30, sigma: 1.5 } },
  { key: "bot:assassin", rating: { mu: 34, sigma: 1.5 } },
];

const keys = (m: ProposedMatch, team: 0 | 1): string[] => m.teams[team].map((s) => s.key).sort();
const sum = (m: ProposedMatch, team: 0 | 1): number => m.teams[team].reduce((a, s) => a + s.rating.mu, 0);

test("the window: starts narrow, widens with the wait, stops at its limit", () => {
  assert.equal(searchWindow(0, DEFAULT_MATCHMAKING), 2.5);
  assert.equal(searchWindow(10_000, DEFAULT_MATCHMAKING), 5);
  assert.equal(searchWindow(40_000, DEFAULT_MATCHMAKING), 12.5);
  assert.equal(searchWindow(3_600_000, DEFAULT_MATCHMAKING), 12.5);
});

test("1v1: players of similar strength meet at once, distant ones only after waiting", () => {
  // Four arrive together: 20, 21, 30, 31. The close pairs play; nobody is matched across the gap.
  const first = findMatches([solo("a", 20), solo("b", 21), solo("c", 30), solo("d", 31)], 1, BOTS, T0);
  assert.equal(first.length, 2);
  assert.deepEqual(first.map((m) => m.tickets.slice().sort()).sort(), [["a", "b"], ["c", "d"]]);
  for (const m of first) assert.ok(Math.abs(m.winChanceA - 0.5) < 0.05);

  // Two players 8 apart: not yet at 0 s and 10 s, matched once one of them has waited 22 s (window 8).
  assert.equal(findMatches([solo("a", 20), solo("b", 28)], 1, [], T0).length, 0);
  assert.equal(findMatches([solo("a", 20, 10), solo("b", 28, 10)], 1, [], T0).length, 0);
  const late = findMatches([solo("a", 20, 22), solo("b", 28, 0)], 1, [], T0);
  assert.equal(late.length, 1, "the long wait of one side is enough: the wider window counts");
  assert.equal(late[0].waitedMs, 22_000);

  // 20 apart is beyond the limit: these two never meet, however long they wait (without bots they keep waiting).
  assert.equal(findMatches([solo("a", 15, 600), solo("b", 35, 600)], 1, [], T0).length, 0);
});

test("the one who waited longest is served first and gets the closest opponent", () => {
  // Three players, one seat pair: the oldest ticket (25) picks 26, not 23; the third keeps waiting.
  const m = findMatches([solo("young", 23, 1), solo("old", 25, 9), solo("mid", 26, 5)], 1, [], T0);
  assert.equal(m.length, 1);
  assert.deepEqual(m[0].tickets, ["old", "mid"]);
});

test("free seats: people first, bots of fitting strength after the wait", () => {
  // Alone in the queue: nothing for 20 s, then a bot close to the player's strength.
  assert.equal(findMatches([solo("a", 29, 19)], 1, BOTS, T0).length, 0);
  const m = findMatches([solo("a", 29, 20)], 1, BOTS, T0);
  assert.equal(m.length, 1);
  assert.deepEqual(keys(m[0], 0), ["a"]);
  assert.deepEqual(keys(m[0], 1), ["bot:tank"], "the bot rated 30 for a player rated 29");
  assert.deepEqual(keys(findMatches([solo("weak", 17, 20)], 1, BOTS, T0)[0], 1), ["bot:laner"]);
  // No bots available: a lone player waits.
  assert.equal(findMatches([solo("a", 29, 500)], 1, [], T0).length, 0);

  // 2v2 with two people after the wait: they play against each other, each with a bot, and the bots even it out.
  const two = findMatches([solo("strong", 30, 25), solo("weak", 22, 3)], 2, BOTS, T0);
  assert.equal(two.length, 1);
  const t = two[0];
  assert.equal(t.teams[0].filter((s) => s.kind === "player").length, 1);
  assert.equal(t.teams[1].filter((s) => s.kind === "player").length, 1);
  assert.ok(Math.abs(sum(t, 0) - sum(t, 1)) <= 4.01, `sums ${sum(t, 0)} and ${sum(t, 1)}`);
  const weakTeam = t.teams.find((team) => team.some((s) => s.key === "weak")) as ProposedMatch["teams"][0];
  const strongTeam = t.teams.find((team) => team.some((s) => s.key === "strong")) as ProposedMatch["teams"][0];
  const botOf = (team: ProposedMatch["teams"][0]): number => (team.find((s) => s.kind === "bot") as { rating: { mu: number } }).rating.mu;
  assert.ok(botOf(weakTeam) > botOf(strongTeam), "the weaker player gets the stronger bot");
  assert.ok(Math.abs(t.winChanceA - 0.5) < 0.1);

  // A full table of people needs no wait and no bot.
  const full = findMatches([solo("a", 24), solo("b", 25), solo("c", 25), solo("d", 26)], 2, BOTS, T0);
  assert.equal(full.length, 1);
  assert.equal(full[0].teams.flat().filter((s) => s.kind === "bot").length, 0);
});

test("teams are evened out", () => {
  // 2v2 with 30, 28, 22, 20: the fair split is 30+20 against 28+22.
  const m = findMatches([solo("p30", 30, 30), solo("p28", 28, 30), solo("p22", 22, 30), solo("p20", 20, 30)], 2, [], T0);
  assert.equal(m.length, 1);
  assert.deepEqual(keys(m[0], 0), ["p20", "p30"]);
  assert.deepEqual(keys(m[0], 1), ["p22", "p28"]);
  assert.equal(sum(m[0], 0), sum(m[0], 1));
  assert.ok(Math.abs(m[0].winChanceA - 0.5) < 1e-9);

  // 4v4 with eight single players of mixed strength: the best split's sums differ by at most 1.
  const eight = [33, 31, 28, 27, 25, 22, 21, 18].map((mu, i) => solo(`p${i}`, mu, 40));
  const big = findMatches(eight, 4, [], T0);
  assert.equal(big.length, 1);
  assert.equal(big[0].teams[0].length, 4);
  assert.equal(big[0].teams[1].length, 4);
  assert.ok(Math.abs(sum(big[0], 0) - sum(big[0], 1)) <= 1, `sums ${sum(big[0], 0)} and ${sum(big[0], 1)}`);
});

test("invited groups stay together", () => {
  // 2v2: a pair and two single players. The pair is one team, whatever that does to the balance.
  const m = findMatches([group("duo", [30, 29], 30), solo("x", 27, 30), solo("y", 26, 30)], 2, BOTS, T0);
  assert.equal(m.length, 1);
  const duoTeam = m[0].teams.findIndex((t) => t.some((s) => s.key === "duo.0"));
  assert.deepEqual(keys(m[0], duoTeam as 0 | 1), ["duo.0", "duo.1"]);
  assert.deepEqual(keys(m[0], (1 - duoTeam) as 0 | 1), ["x", "y"]);

  // 4v4: a group of three, a pair, three single players: 3+1 against 2+2, the groups whole.
  const tickets = [group("trio", [26, 25, 24], 40), group("duo", [27, 23], 40), solo("s1", 25, 40), solo("s2", 26, 40), solo("s3", 24, 40)];
  const big = findMatches(tickets, 4, BOTS, T0);
  assert.equal(big.length, 1);
  const teamOf = (key: string): number => big[0].teams.findIndex((t) => t.some((s) => s.key === key));
  assert.equal(new Set(["trio.0", "trio.1", "trio.2"].map(teamOf)).size, 1);
  assert.equal(new Set(["duo.0", "duo.1"].map(teamOf)).size, 1);
  assert.notEqual(teamOf("trio.0"), teamOf("duo.0"), "3 + 2 do not fit on one team of four");
  assert.equal(big[0].teams.flat().filter((s) => s.kind === "bot").length, 0);

  // Two groups of three in a 4v4 and nobody else: after the wait each gets one bot, the groups face each other.
  const threes = findMatches([group("g1", [25, 25, 25], 25), group("g2", [27, 27, 27], 25)], 4, BOTS, T0);
  assert.equal(threes.length, 1);
  assert.equal(threes[0].teams[0].filter((s) => s.kind === "bot").length, 1);
  assert.equal(threes[0].teams[1].filter((s) => s.kind === "bot").length, 1);
  assert.ok(Math.abs(sum(threes[0], 0) - sum(threes[0], 1)) <= 2.01, "the bots make up for the 6 points between the groups");

  // A group larger than a team cannot queue for that mode.
  assert.equal(findMatches([group("five", [25, 25, 25, 25, 25], 100)], 4, BOTS, T0).length, 0);
  // Two pairs that would have to share one team of two are simply opponents.
  const pairs = findMatches([group("d1", [25, 25]), group("d2", [26, 26])], 2, BOTS, T0);
  assert.equal(pairs.length, 1);
});

test("bots in one match: different types while they fit about as well", () => {
  // A lone player in a 4v4 after the wait: seven bots. The type that fits exactly is taken up to three times, the
  // others fill in around it; no type is repeated without need, and none is taken for variety's sake alone.
  const m = findMatches([solo("a", 26, 30)], 4, BOTS, T0);
  assert.equal(m.length, 1);
  const bots = m[0].teams.flat().filter((s) => s.kind === "bot");
  assert.equal(bots.length, 7);
  const perType = new Map<string, number>();
  for (const b of bots) perType.set(b.key, (perType.get(b.key) ?? 0) + 1);
  assert.ok(perType.size >= 4, `${perType.size} types`);
  assert.ok(Math.max(...perType.values()) <= 3);
  // With one type only there is no choice, and the match is still made.
  const one = findMatches([solo("a", 26, 30)], 4, [BOTS[2]], T0);
  assert.equal(one[0].teams.flat().filter((s) => s.key === "bot:poke").length, 7);
  assert.ok(Math.abs(sum(m[0], 0) - sum(m[0], 1)) <= 4.01, `sums ${sum(m[0], 0)} and ${sum(m[0], 1)}`);
});

test("several matches from one queue, each ticket in at most one", () => {
  const tickets = Array.from({ length: 9 }, (_, i) => solo(`p${i}`, 20 + i, 60));
  const ms = findMatches(tickets, 1, [], T0);
  assert.equal(ms.length, 4);
  const used = ms.flatMap((m) => m.tickets);
  assert.equal(new Set(used).size, 8);
});

test("attempt limits: counted per caller in memory, addresses only as keyed hashes", () => {
  const lim = new RateLimiter({ register: { limit: 2, windowMs: 1000 }, registerGlobal: { limit: 100, windowMs: 1000 }, login: { limit: 3, windowMs: 1000 }, api: { limit: 5, windowMs: 1000 }, rename: { limit: 1, windowMs: 1000 }, maxEntries: 50 });
  const k = lim.callerKey("203.0.113.7");
  assert.equal(k.includes("203"), false);
  assert.equal(k, lim.callerKey("::ffff:203.0.113.7"));
  assert.notEqual(k, new RateLimiter().callerKey("203.0.113.7"), "another process, another key");
  assert.equal(lim.take("register", k, 0).ok, true);
  assert.equal(lim.take("register", k, 10).ok, true);
  const third = lim.take("register", k, 20);
  assert.equal(third.ok, false);
  assert.equal(third.retryAfterMs, 980);
  assert.equal(lim.take("login", k, 20).ok, true, "rules are counted apart");
  assert.equal(lim.take("register", lim.callerKey("203.0.113.8"), 20).ok, true, "callers are counted apart");
  assert.equal(lim.take("register", k, 1001).ok, true, "a new window");
  lim.refund("register", k);
  assert.equal(lim.take("register", k, 1002).ok, true);
  // What has expired is forgotten, and the table cannot grow without bound.
  for (let i = 0; i < 500; i++) lim.take("api", `caller-${i}`, 5000);
  assert.ok(lim.size <= 50);
  lim.sweep(10_000);
  assert.equal(lim.size, 0);

  // One IPv6 /64 is one caller; IPv4 addresses are counted whole.
  assert.equal(addressGroup("2001:db8:1:2:aaaa:bbbb:cccc:dddd"), addressGroup("2001:db8:1:2::1"));
  assert.notEqual(addressGroup("2001:db8:1:2::1"), addressGroup("2001:db8:1:3::1"));
  assert.equal(addressGroup("::1"), "0:0:0:0");
  assert.equal(addressGroup("fe80::1%eth0"), "fe80:0:0:0");
  assert.equal(addressGroup("198.51.100.4"), "198.51.100.4");
});
