// The rating at staged histories: what should happen to the numbers when a known thing happens on the field.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Rating, RatingConfig } from "../src/index.ts";
import { conservative, DEFAULT_RATING, DEFAULT_TIERS, initialRating, isRanked, levelOfMode, mergeByKey, rateAbort, rateMatch, rateTeams, tierOf, winProbability } from "../src/index.ts";

/** A small seeded generator, so that the staged histories are the same on every run. */
function rng(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

/** The world behind the staged histories: a team wins with the chance its hidden skills give it. */
function trueWinChance(a: number[], b: number[], beta = DEFAULT_RATING.beta): number {
  const sum = (x: number[]): number => x.reduce((p, q) => p + q, 0);
  return 1 / (1 + Math.exp((sum(b) - sum(a)) / (beta * Math.sqrt(a.length + b.length))));
}

const close = (a: number, b: number, eps: number, what: string): void => assert.ok(Math.abs(a - b) <= eps, `${what}: ${a} vs ${b}`);

test("reference value: two new players, one wins (the published numbers of the method)", () => {
  const cfg: RatingConfig = { ...DEFAULT_RATING, tau: 0 };
  const [[w], [l]] = rateTeams([[initialRating()], [initialRating()]], [1, 0], cfg);
  close(w.mu, 27.6352, 0.0001, "winner mean");
  close(l.mu, 22.3648, 0.0001, "loser mean");
  close(w.sigma, 8.0655, 0.0001, "winner uncertainty");
  close(l.sigma, 8.0655, 0.0001, "loser uncertainty");
});

test("a strong player rises and the uncertainty falls", () => {
  // A new account that is in truth far above the field (35 against opponents settled at 25) plays thirty 1v1 matches.
  const next = rng(11);
  let me = initialRating();
  const mus: number[] = [me.mu];
  const sigmas: number[] = [me.sigma];
  let wins = 0;
  for (let i = 0; i < 30; i++) {
    const opponent: Rating = { mu: 25, sigma: 2 };
    const won = next() < trueWinChance([35], [25]);
    if (won) wins++;
    [[me]] = rateTeams([[me], [opponent]], won ? [1, 0] : [0, 1]);
    mus.push(me.mu);
    sigmas.push(me.sigma);
  }
  assert.ok(wins >= 24, `the strong player wins most matches (${wins}/30)`);
  assert.ok(me.mu > 31, `mean climbed from 25 to ${me.mu.toFixed(2)}`);
  assert.ok(conservative(me) > conservative(initialRating()) + 15, "the cautious estimate climbed even more, because the doubt went away");
  for (let i = 1; i < sigmas.length; i++) assert.ok(sigmas[i] < sigmas[i - 1], `uncertainty falls with every match (match ${i})`);
  // Wins that were expected carry little news, so the doubt about a far superior player falls slowly: to about half.
  assert.ok(me.sigma < 4.5, `uncertainty fell from 8.33 to ${me.sigma.toFixed(2)}`);
  // The first matches move the rating much more than the last ones.
  assert.ok(Math.abs(mus[1] - mus[0]) > 4 * Math.abs(mus[30] - mus[29]));
});

test("a field of hidden skills is put in the right order by 2v2 matches with changing partners", () => {
  const next = rng(2026);
  const skills = [10, 14, 17, 20, 23, 25, 27, 30, 33, 36, 40, 44];
  const ratings = skills.map(() => initialRating());
  for (let m = 0; m < 1500; m++) {
    const order = skills.map((_, i) => i).sort(() => next() - 0.5);
    const a = [order[0], order[1]];
    const b = [order[2], order[3]];
    const aWins = next() < trueWinChance(a.map((i) => skills[i]), b.map((i) => skills[i]));
    const [na, nb] = rateTeams([a.map((i) => ratings[i]), b.map((i) => ratings[i])], aWins ? [1, 0] : [0, 1]);
    a.forEach((i, k) => (ratings[i] = na[k]));
    b.forEach((i, k) => (ratings[i] = nb[k]));
  }
  // Rank correlation between hidden skill and rating.
  const rankOf = (xs: number[]): number[] => xs.map((x) => xs.filter((y) => y < x).length);
  const r1 = rankOf(skills);
  const r2 = rankOf(ratings.map((r) => r.mu));
  const n = skills.length;
  const d2 = r1.reduce((s, r, i) => s + (r - r2[i]) ** 2, 0);
  const spearman = 1 - (6 * d2) / (n * (n * n - 1));
  assert.ok(spearman > 0.95, `rank correlation ${spearman.toFixed(3)}`);
  assert.ok(ratings[11].mu - ratings[0].mu > 20, "best and worst are far apart");
  for (const r of ratings) assert.ok(r.sigma < 3 && r.sigma > 0.8, `uncertainty settled at ${r.sigma.toFixed(2)}`);
  // The scale does not drift: the field's mean stays where it started.
  close(ratings.reduce((s, r) => s + r.mu, 0) / n, 25, 1.5, "mean of the field");
});

test("a team of unequal players is rated as a whole and fairly", () => {
  const strong: Rating = { mu: 35, sigma: 2 };
  const weak: Rating = { mu: 15, sigma: 2 };
  const even: Rating = { mu: 25, sigma: 2 };
  // 35 + 15 against 25 + 25: the model sees an even match.
  close(winProbability([strong, weak], [even, even]), 0.5, 1e-12, "win chance");
  const [[s, w], [e1, e2]] = rateTeams([[strong, weak], [even, even]], [1, 0]);
  // Both members of the winning team gain the same, both of the losing team lose the same, and gain equals loss:
  // the strong player is not paid for carrying, the weak one is not punished for being carried.
  const gain = s.mu - strong.mu;
  assert.ok(gain > 0);
  close(w.mu - weak.mu, gain, 1e-12, "weak member's gain");
  close(even.mu - e1.mu, gain, 1e-12, "loss of the other team");
  close(even.mu - e2.mu, gain, 1e-12, "loss of the other team");

  // A team that is expected to win gains little for it and loses much if it fails.
  const fav = rateTeams([[strong, even], [weak, even]], [1, 0]);
  const upset = rateTeams([[strong, even], [weak, even]], [0, 1]);
  const expectedGain = fav[0][0].mu - strong.mu;
  const upsetLoss = strong.mu - upset[0][0].mu;
  assert.ok(winProbability([strong, even], [weak, even]) > 0.9);
  assert.ok(upsetLoss > 8 * expectedGain, `losing as the favourite costs ${upsetLoss.toFixed(3)}, winning pays ${expectedGain.toFixed(3)}`);

  // Within a team the result is shared by uncertainty: a newcomer next to a veteran moves more, in the ratio of
  // their variances (plus the small constant added before each match).
  const veteran: Rating = { mu: 25, sigma: 2 };
  const newcomer = initialRating();
  const [[v, n]] = rateTeams([[veteran, newcomer], [even, even]], [1, 0]);
  const t2 = DEFAULT_RATING.tau ** 2;
  close((n.mu - newcomer.mu) / (v.mu - veteran.mu), (newcomer.sigma ** 2 + t2) / (veteran.sigma ** 2 + t2), 1e-9, "share of the result");
  assert.ok(n.sigma < newcomer.sigma - 0.5, "the newcomer's uncertainty falls clearly");
  assert.ok(Math.abs(v.sigma - veteran.sigma) < 0.05, "the veteran's hardly changes");

  // Team size does not matter to the rule: 4v4 works the same way.
  const four = rateTeams([[strong, weak, even, even], [even, even, even, even]], [0, 1]);
  for (const m of four[0]) assert.ok(m.mu < 35.01);
  close(four[0][0].mu - strong.mu, four[0][1].mu - weak.mu, 1e-12, "4v4: same change for every member with the same uncertainty");
});

test("draws: equal teams keep their means, the better team loses a little", () => {
  const a: Rating = { mu: 25, sigma: 3 };
  const [[x], [y]] = rateTeams([[a], [a]], [0, 0]);
  close(x.mu, 25, 1e-12, "mean");
  close(y.mu, 25, 1e-12, "mean");
  assert.ok(x.sigma < a.sigma, "a draw is information too");
  const [[hi], [lo]] = rateTeams([[{ mu: 30, sigma: 3 }], [{ mu: 20, sigma: 3 }]], [0, 0]);
  assert.ok(hi.mu < 30 && lo.mu > 20);
});

test("bot ratings stay stable over thousands of matches", () => {
  // Three bot types of fixed, different strength fill seats in 2v2 matches next to a changing crowd of players.
  const next = rng(77);
  const botSkill = { laner: 22, poke: 27, tank: 31 } as const;
  const names = Object.keys(botSkill) as (keyof typeof botSkill)[];
  const bots = new Map<string, Rating>(names.map((n) => [n, initialRating()]));
  const crowd = Array.from({ length: 40 }, (_, i) => ({ skill: 12 + (i * 26) / 39, rating: initialRating() }));
  const trace = new Map<string, number[]>(names.map((n) => [n, []]));
  for (let m = 0; m < 4000; m++) {
    const p1 = crowd[Math.floor(next() * crowd.length)];
    let p2 = crowd[Math.floor(next() * crowd.length)];
    while (p2 === p1) p2 = crowd[Math.floor(next() * crowd.length)];
    const b1 = names[Math.floor(next() * 3)];
    const b2 = names[Math.floor(next() * 3)];
    const aWins = next() < trueWinChance([p1.skill, botSkill[b1]], [p2.skill, botSkill[b2]]);
    const updates = rateMatch(
      [
        { key: "p1", team: 0, rating: p1.rating },
        { key: b1, team: 0, rating: bots.get(b1) as Rating },
        { key: "p2", team: 1, rating: p2.rating },
        { key: b2, team: 1, rating: bots.get(b2) as Rating },
      ],
      aWins ? 0 : 1,
    );
    const merged = mergeByKey(updates);
    p1.rating = (merged.get("p1") as { after: Rating }).after;
    p2.rating = (merged.get("p2") as { after: Rating }).after;
    for (const n of names) {
      const u = merged.get(n);
      if (u) bots.set(n, u.after);
      if (m >= 1000) (trace.get(n) as number[]).push((bots.get(n) as Rating).mu);
    }
  }
  const mean = (xs: number[]): number => xs.reduce((a, b) => a + b, 0) / xs.length;
  const means = names.map((n) => mean(trace.get(n) as number[]));
  // The order of the bots is right and the gaps are about the true gaps (5 and 4).
  assert.ok(means[0] < means[1] && means[1] < means[2], `order ${means.map((x) => x.toFixed(1)).join(" < ")}`);
  close(means[1] - means[0], 5, 2.5, "gap laner to poke");
  close(means[2] - means[1], 4, 2.5, "gap poke to tank");
  for (const n of names) {
    const xs = trace.get(n) as number[];
    const lo = Math.min(...xs);
    const hi = Math.max(...xs);
    // After the first thousand matches a bot's rating moves in a narrow band: no drift, no runaway.
    assert.ok(hi - lo < 6, `${n}: band ${lo.toFixed(1)} to ${hi.toFixed(1)}`);
    close(mean(xs.slice(0, 1000)), mean(xs.slice(-1000)), 1.5, `${n}: early and late mean`);
    const sigma = (bots.get(n) as Rating).sigma;
    assert.ok(sigma > 0.5 && sigma < 2, `${n}: uncertainty settles (${sigma.toFixed(2)}), it neither vanishes nor grows`);
  }
});

test("one key on several seats is rated once", () => {
  const bot: Rating = { mu: 25, sigma: 3 };
  const human: Rating = { mu: 25, sigma: 3 };
  // The same bot type on both teams: its win and its loss cancel.
  const both = mergeByKey(
    rateMatch(
      [
        { key: "h", team: 0, rating: human },
        { key: "bot", team: 0, rating: bot },
        { key: "bot", team: 1, rating: bot },
        { key: "bot", team: 1, rating: bot },
      ],
      0,
    ),
  );
  const b = both.get("bot") as { after: Rating; results: string[] };
  assert.deepEqual(b.results, ["win", "loss", "loss"]);
  assert.ok(b.after.mu < 25 && b.after.mu > 24, "two losses and a win, averaged: slightly down, counted once");
  assert.ok((both.get("h") as { after: Rating }).after.mu > 25);
});

test("leaving: whoever leaves is rated as a loser, the others on the real result; an aborted match changes nothing else", () => {
  const r: Rating = { mu: 25, sigma: 3 };
  const seats = [
    { key: "a1", team: 0 as const, rating: r },
    { key: "a2", team: 0 as const, rating: r, left: true },
    { key: "b1", team: 1 as const, rating: r },
    { key: "b2", team: 1 as const, rating: r },
  ];
  const won = rateMatch(seats, 0);
  const by = (k: string): { after: Rating; result: string; left: boolean } => won.find((u) => u.key === k) as { after: Rating; result: string; left: boolean };
  assert.ok(by("a1").after.mu > 25, "the one who stayed gets the win");
  assert.equal(by("a1").result, "win");
  assert.equal(by("a2").result, "loss", "the leaver gets a loss although the team won");
  close(by("a2").after.mu, by("b1").after.mu, 1e-12, "and loses exactly what a loser of this match loses");
  assert.ok(by("b1").after.mu < 25);

  const lost = rateMatch(seats, 1);
  close((lost.find((u) => u.key === "a2") as { after: Rating }).after.mu, (lost.find((u) => u.key === "a1") as { after: Rating }).after.mu, 1e-12, "on a lost match the leaver loses like the team");

  const aborted = rateAbort(seats);
  assert.deepEqual(
    aborted.map((u) => u.key),
    ["a2"],
    "only the leaver is touched by an aborted match",
  );
  assert.ok(aborted[0].after.mu < 25);
  assert.deepEqual(rateAbort(seats.map((s) => ({ ...s, left: false }))), [], "nobody left, nothing changes");
});

test("what is shown: a tier, and only for the ranked level", () => {
  assert.equal(tierOf(initialRating(), 0), "Unplaced");
  assert.equal(tierOf({ mu: 40, sigma: 1 }, 4), "Unplaced", "placement matches first");
  assert.equal(tierOf({ mu: 15, sigma: 2 }, 5), "Bronze");
  assert.equal(tierOf({ mu: 18, sigma: 2 }, 5), "Silver");
  assert.equal(tierOf({ mu: 25, sigma: 2.5 }, 30), "Gold");
  assert.equal(tierOf({ mu: 28.1, sigma: 2 }, 30), "Platinum");
  assert.equal(tierOf({ mu: 40, sigma: 2 }, 30), "Diamond");
  // The same mean with more doubt is a lower tier: the tier is a cautious statement.
  assert.equal(tierOf({ mu: 28.1, sigma: 6 }, 30), "Silver");
  assert.equal(DEFAULT_TIERS.names.length, DEFAULT_TIERS.bounds.length + 1);

  assert.equal(levelOfMode("scripted"), "full");
  assert.equal(levelOfMode("full"), "full");
  assert.equal(levelOfMode("human"), "human");
  assert.equal(levelOfMode("base"), "base");
  assert.equal(levelOfMode("noMovement"), "noMovement");
  assert.deepEqual(
    ["human", "base", "noMovement", "full"].map((l) => isRanked(l as "full")),
    [false, false, false, true],
  );
});
