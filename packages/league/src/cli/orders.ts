// node packages/league/src/cli/orders.ts --out <directory> [--map backstreet --mode 1v1] [--scripts needle,mire]
//      [--passes 1] [--generations 5] [--variants 20] [--seed 1] [--confirm-seeds 1-6] [--margin 0.03]
//      [--jobs 8] [--no-confirm] [--write]
//
// Purchase orders that follow the prices: run it after every change to content/pricing.json.
//
// For every example script (its kit and its tactics stay) it searches the order of purchases, the Augment cycle
// and the moment of each upgrade that wins most against the other scripts with their present orders. The search
// plays with the fast TypeScript tactic (meta/orders.ts). Then the script itself plays its present order, the
// order it was written with and the three best orders of the search against the other scripts, and the best of
// them in script play is taken if it beats the present order by the margin; otherwise the present order stays.
// Scripts are done one after the other, and each meets the orders the ones before it have just taken.
//
// --write puts the result into content/scripts/orders.json and content/scripts/common/orders.lua, which the
// scripts read (per team size: the 1v1 and the 4v4 have orders of their own). Without it the run only reports.
// Every match is in a journal in --out: the same command again continues an interrupted run.
// At most twelve matches at once (--jobs, default eight). Exit code: 0 done, 1 error.
import { mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import type { ProgramDef } from "@cyberlane/sim";
import { createPrng } from "@cyberlane/sim";
import { intOption, parseArgs, seedList } from "../args.ts";
import { CONTENT_DIR, loadContent } from "../content.ts";
import { codeFingerprint } from "../scriptLeague.ts";
import type { BuildBook } from "../scripts.ts";
import { ORDER_PREFIX } from "../scripts.ts";
import { createPool } from "../search/pool.ts";
import type { LuaJob } from "../meta/luaPool.ts";
import { createLuaPool } from "../meta/luaPool.ts";
import { rateAgainstMixture, tableOf } from "../meta/matrix.ts";
import type { Opponent, OrderResult } from "../meta/orders.ts";
import { orderKey, orderSearchDefaults, repairOrder, searchOrders, spaceOf } from "../meta/orders.ts";
import type { Order, OrderFile } from "../meta/playstyles.ts";
import { HAND_ORDERS, ORDER_FILE, PLAYSTYLES, loadKits, orderFor, orderProblems, ordersLua, readOrderFile, specOf } from "../meta/playstyles.ts";

interface Tried {
  label: string;
  order: Order;
  /** Rate against the field with the TypeScript tactic, if the search measured this order. */
  search: number | null;
  /** Rate against the other scripts in script play, with its 95 % interval. */
  rate: number;
  low: number;
  high: number;
  games: number;
}

interface ScriptReport {
  name: string;
  pass: number;
  searched: number;
  /** Rate of the present order and of the best order in the search (TypeScript tactic). */
  searchStart: number;
  searchBest: number;
  tried: Tried[];
  chosen: string;
  changed: boolean;
  order: Order;
}

function describe(order: Order): string {
  const steps = order.opening.map((s) => ("augment" in s ? s.augment : "replace" in s ? `${s.replace}>${s.program}@${s.at}` : s.program.toUpperCase()));
  return `${steps.join(" ")} | ${order.cycle.join(" ")}`;
}

function pct(x: number): string {
  return (x * 100).toFixed(0) + " %";
}

async function main(): Promise<number> {
  const args = parseArgs(process.argv.slice(2));
  const out = args.options.out;
  if (!out) throw new Error("--out <directory> is required: the journals there make the run resumable");
  mkdirSync(out, { recursive: true });
  const mapId = args.options.map ?? "backstreet";
  const modeId = args.options.mode ?? (mapId === "district" ? "4v4" : "1v1");
  const content = loadContent(mapId, modeId);
  const size = String(content.mode.teamSize);
  const jobs = Math.max(1, Math.min(12, intOption(args, "jobs", 8)));
  const scripts = args.options.scripts ? args.options.scripts.split(",") : PLAYSTYLES;
  for (const s of scripts) if (!PLAYSTYLES.includes(s)) throw new Error(`unknown script "${s}" (known: ${PLAYSTYLES.join(", ")})`);
  const o = orderSearchDefaults(mapId, modeId);
  o.seed = intOption(args, "seed", 1);
  o.generations = intOption(args, "generations", o.generations);
  o.variants = intOption(args, "variants", o.variants);
  const passes = intOption(args, "passes", 1);
  const confirm = args.options["no-confirm"] === undefined;
  const confirmSeeds = seedList(args.options["confirm-seeds"] ?? (mapId === "district" ? "1-2" : "1-6"));
  const margin = args.options.margin ? Number(args.options.margin) : 0.03;
  const kits = await loadKits();
  const augments = Object.keys(content.balance.augments);
  const file: OrderFile = readOrderFile();
  const current: Record<string, Order> = {};
  for (const name of PLAYSTYLES) {
    const kit: Record<string, ProgramDef> = kits[name];
    current[name] = repairOrder(orderFor(file, content.mode.teamSize, name), spaceOf(name, augments));
    const bad = orderProblems(current[name], kit, augments);
    if (bad.length > 0) throw new Error(`order of ${name}: ${bad.join("; ")}`);
  }
  // The TypeScript league's journal does not know the code it was played with; the file name does.
  const ts = createPool({ workers: jobs, journal: join(out, `orders-${mapId}.ts-${codeFingerprint().slice(0, 10)}.journal.jsonl`) });
  const lua = createLuaPool({ processes: confirm ? jobs : 0, journal: join(out, `orders-${mapId}.lua.journal.jsonl`), maxMinutes: o.maxMinutes });
  const started = Number(process.hrtime.bigint()) / 1e9;
  const reports: ScriptReport[] = [];
  const lines: string[] = [];
  const say = (line: string): void => {
    lines.push(line);
    process.stderr.write(line + "\n");
  };
  say(`${mapId} ${modeId}: purchase orders for ${scripts.join(", ")}; ${passes} pass${passes === 1 ? "" : "es"}, ${o.generations} generations of ${o.variants} variants, seeds ${o.rounds.join("/")} per stage; confirmation ${confirm ? `with seeds ${confirmSeeds[0]} to ${confirmSeeds[confirmSeeds.length - 1]}, margin ${pct(margin)}` : "off"}`);
  for (let pass = 1; pass <= passes; pass++) {
    for (const name of scripts) {
      const kit = kits[name];
      const space = spaceOf(name, augments);
      const others = PLAYSTYLES.filter((n) => n !== name);
      const field: Opponent[] = others.map((n) => ({ name: `field-${n}`, build: specOf(`field-${n}`, current[n], kits[n]), weight: 1 }));
      const hand = repairOrder(HAND_ORDERS[name], space);
      const rng = createPrng((o.seed * 7919 + PLAYSTYLES.indexOf(name) * 104729 + pass * 31) >>> 0);
      const found = await searchOrders(ts, rng, name, kit, space, [current[name], hand], field, o);
      const best = found.ranked[0];
      const searchStart = found.start[0].rate;
      // What goes to script play: the present order, the hand-written one, the search's three best.
      const candidates: { label: string; order: Order; search: number | null }[] = [{ label: "present", order: current[name], search: searchStart }];
      const seen = new Set([orderKey(current[name])]);
      const add = (label: string, r: OrderResult | { order: Order; rate: number | null }): void => {
        const key = orderKey(r.order);
        if (seen.has(key)) return;
        seen.add(key);
        candidates.push({ label, order: r.order, search: r.rate });
      };
      add("as written", found.start[1] ?? { order: hand, rate: null });
      let n = 0;
      for (const r of found.ranked) {
        if (n >= 3) break;
        if (seen.has(orderKey(r.order))) continue;
        add(`search ${++n}`, r);
      }
      let tried: Tried[];
      if (confirm) {
        const book: BuildBook = {};
        for (const other of others) book[`cur-${other}`] = specOf(`cur-${other}`, current[other], kits[other]);
        const types = candidates.map((c, i) => {
          const key = `try-${name}-${pass}-${i}`;
          book[key] = specOf(key, c.order, kit);
          return `${ORDER_PREFIX}${name}:${key}`;
        });
        const opponents = others.map((other) => `${ORDER_PREFIX}${other}:cur-${other}`);
        const list: LuaJob[] = [];
        for (const type of types) {
          for (const opp of opponents) {
            for (const seed of confirmSeeds) {
              list.push({ map: mapId, mode: modeId, a: type, b: opp, seed });
              list.push({ map: mapId, mode: modeId, a: opp, b: type, seed });
            }
          }
        }
        const records = await lua.run(list, book);
        tried = candidates.map((c, i) => {
          const mine = records.filter((r) => r.a === types[i] || r.b === types[i]);
          const row = tableOf([types[i]].concat(opponents), mine)[0].slice(1);
          const r = rateAgainstMixture(row, opponents.map(() => 1));
          return { label: c.label, order: c.order, search: c.search, rate: r.rate, low: r.low, high: r.high, games: r.games };
        });
      } else {
        tried = candidates.map((c) => ({ label: c.label, order: c.order, search: c.search, rate: c.search ?? 0, low: 0, high: 1, games: 0 }));
      }
      // The best in script play is taken if it beats the present order by the margin.
      let pick = tried[0];
      for (const t of tried.slice(1)) if (t.rate > pick.rate) pick = t;
      if (pick !== tried[0] && pick.rate < tried[0].rate + margin) pick = tried[0];
      const changed = pick !== tried[0];
      current[name] = pick.order;
      reports.push({ name, pass, searched: found.ranked.length, searchStart, searchBest: best ? best.rate : searchStart, tried, chosen: pick.label, changed, order: pick.order });
      say("");
      say(`${name} (pass ${pass}): the search took the present order from ${pct(searchStart)} to ${pct(best ? best.rate : searchStart)} against the field (TypeScript tactic)`);
      say(["  order".padEnd(14), "search".padStart(7), "script".padStart(7), "95 % interval".padStart(14), "matches".padStart(8), "  purchases | cycle"].join(" "));
      for (const t of tried) {
        say([("  " + t.label).padEnd(14), (t.search === null ? "" : pct(t.search)).padStart(7), (t.games > 0 ? pct(t.rate) : "").padStart(7), (t.games > 0 ? `${(t.low * 100).toFixed(0)} to ${(t.high * 100).toFixed(0)} %` : "").padStart(14), String(t.games).padStart(8), "  " + describe(t.order)].join(" "));
      }
      say(`  taken: ${pick.label}${changed ? "" : " (nothing beat it by the margin)"}`);
    }
  }
  await ts.close();
  await lua.close();
  const elapsed = Number(process.hrtime.bigint()) / 1e9 - started;
  say("");
  say(`${ts.stats.played} matches with the TypeScript tactic and ${lua.stats.played} in script play in this run (${ts.stats.fromJournal} and ${lua.stats.fromJournal} from the journals), ${elapsed.toFixed(0)} s on ${jobs} workers`);
  writeFileSync(join(out, `orders-${mapId}.txt`), lines.join("\n") + "\n");
  writeFileSync(join(out, `orders-${mapId}.json`), JSON.stringify({ map: mapId, mode: modeId, options: o, confirmSeeds, margin, reports, orders: current }, null, 1) + "\n");
  if (args.options.write !== undefined) {
    file.note = "Purchase orders of the example scripts by team size, written by `npm run orders -- --write`. The scripts read common/orders.lua, which is made from this file.";
    file.madeFor[size] = content.fingerprint.pricing + content.fingerprint.balance;
    file.orders[size] = {};
    for (const name of PLAYSTYLES) file.orders[size][name] = current[name];
    writeFileSync(ORDER_FILE, JSON.stringify(file, null, 1) + "\n");
    writeFileSync(join(CONTENT_DIR, "scripts", "common", "orders.lua"), ordersLua(file));
    say(`written: content/scripts/orders.json and content/scripts/common/orders.lua (team size ${size})`);
  }
  return 0;
}

main().then(
  (code) => {
    process.exitCode = code;
  },
  (err: unknown) => {
    console.error(err instanceof Error ? (err.stack ?? err.message) : String(err));
    process.exitCode = 1;
  },
);
