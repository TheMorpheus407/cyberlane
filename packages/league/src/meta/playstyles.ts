// The eleven example scripts as ways to play: a kit of Programs and a tactic that stay, and a purchase order that
// is free. A player rewrites the order of a script when prices change; the league does the same
// (meta/orders.ts), and this file is what both sides of that agree on.
//
// An order names Programs by their id in the script's kit. The kits live in Lua (content/scripts/bot-*/kit.lua)
// and are read from there through the script host, so that there is one source for every definition.
import { existsSync, readFileSync } from "node:fs";
import { join } from "node:path";
import type { BuildSpec, Step } from "@cyberlane/botclient";
import { UPLINK } from "@cyberlane/botclient";
import { createScriptHost } from "@cyberlane/script-host";
import { loadScript } from "@cyberlane/script-host/node";
import type { ProgramDef } from "@cyberlane/sim";
import { buildPlayerView, createContext, createWorld, teamName } from "@cyberlane/sim";
import { CONTENT_DIR, loadContent } from "../content.ts";

/** One purchase of an order: an Augment level, a Program of the kit, or a swap of one Program for another. */
export type OrderStep = { augment: string } | { program: string } | { replace: string; program: string; at: number };

export interface Order {
  opening: OrderStep[];
  /** Augments bought round and round after the opening. */
  cycle: string[];
}

/** Orders by team size ("1", "4") and script name. This is content/scripts/orders.json. */
export interface OrderFile {
  note: string;
  /** Fingerprint of the prices each team size's orders were made for. */
  madeFor: Record<string, string>;
  orders: Record<string, Record<string, Order>>;
}

export const PLAYSTYLES = ["needle", "lockdown", "stinger", "bulwark", "lunge", "mire", "ghost", "baseline", "snare", "ram", "carry"];

/**
 * Scripts whose style is a restriction on what they buy: the Augments their order may contain. The carry buys
 * for its weapon only (by decision: a Program-less carry of Weapon Power and Fire Rate is a legitimate style).
 */
export const AUGMENTS_OF: Record<string, string[]> = {
  carry: ["weapon", "fireRate", "attackRange", "projectileSpeed", "critChance", "lifesteal", "kineticPen"],
};

/**
 * The orders the scripts were written with, as data: what the hand-written `opening` of each main.lua buys.
 * Conditions of the hand-written orders are flattened (a swap "once build and purse are worth 7000" stays; a
 * choice at the counter becomes the order it usually takes). The optimiser starts from these.
 */
export const HAND_ORDERS: Record<string, Order> = {
  needle: {
    opening: [{ program: "needle" }, { augment: "compute" }, { program: "lance" }, { augment: "compute" }, { augment: "integrity" }, { replace: "needle", program: "bodkin", at: 7000 }],
    cycle: ["compute", "integrity", "compute", "bandwidth", "weapon", "plating"],
  },
  lockdown: {
    opening: [{ program: "spike" }, { program: "lock" }, { augment: "compute" }, { augment: "integrity" }, { replace: "lock", program: "clamp", at: 6000 }],
    cycle: ["compute", "integrity", "compute", "weapon", "plating", "bandwidth"],
  },
  stinger: {
    opening: [{ program: "sting" }, { augment: "integrity" }, { augment: "fireRate" }, { program: "third" }, { augment: "fireRate" }, { augment: "integrity" }, { program: "quicken" }],
    cycle: ["fireRate", "weapon", "integrity", "fireRate", "plating", "weapon"],
  },
  bulwark: {
    opening: [{ program: "bulwark" }, { augment: "integrity" }, { program: "patch" }, { augment: "plating" }],
    cycle: ["integrity", "weapon", "plating", "integrity", "firewall", "weapon"],
  },
  lunge: {
    opening: [{ program: "lunge" }, { augment: "weapon" }, { program: "finish" }, { program: "slip" }],
    cycle: ["weapon", "weapon", "integrity", "mobility", "weapon", "fireRate"],
  },
  mire: {
    opening: [{ program: "pulse" }, { augment: "compute" }, { program: "mire" }, { augment: "integrity" }],
    cycle: ["compute", "integrity", "compute", "bandwidth", "plating", "weapon"],
  },
  ghost: { opening: [], cycle: ["weapon", "integrity", "weapon", "fireRate", "plating"] },
  baseline: { opening: [], cycle: ["weapon", "integrity", "weapon", "fireRate", "plating"] },
  snare: {
    opening: [{ program: "spear" }, { program: "snare" }, { augment: "compute" }, { augment: "integrity" }, { augment: "compute" }],
    cycle: ["compute", "integrity", "bandwidth", "compute", "plating", "weapon"],
  },
  ram: {
    opening: [{ program: "ram" }, { augment: "weapon" }, { program: "aegis" }, { augment: "fireRate" }, { augment: "integrity" }, { program: "stride" }],
    cycle: ["weapon", "fireRate", "integrity", "weapon", "plating", "fireRate"],
  },
  carry: { opening: [], cycle: ["weapon", "fireRate", "weapon", "fireRate", "attackRange", "critChance"] },
};

export type Kits = Record<string, Record<string, ProgramDef>>;

let kitsPromise: Promise<Kits> | null = null;

const DUMP = `
local cl = require("cyberlane")
local kit = require("kit")
function on_window(view)
  local names = {}
  for name, value in pairs(kit) do
    if type(value) == "table" and value.id and value.root then names[#names + 1] = name end
  end
  table.sort(names)
  local programs = {}
  for _, name in ipairs(names) do programs[#programs + 1] = kit[name] end
  cl.commit({ augments = {}, programs = programs })
end
`;

async function dumpKit(name: string): Promise<Record<string, ProgramDef>> {
  const pkg = loadScript("bot-" + name);
  if (pkg.files["kit.lua"] === undefined) return {};
  const content = loadContent("backstreet", "1v1");
  const ctx = createContext(content.map, content.balance, content.mode, content.pricing);
  const world = createWorld(ctx, 1);
  const host = await createScriptHost({
    package: { manifest: { name: "kit-of-" + name, api: 1, automation: "full", main: "dump.lua", modules: ["kit.lua"] }, files: { "dump.lua": DUMP, "kit.lua": pkg.files["kit.lua"] } },
    params: {},
    init: { seat: 0, team: teamName(0), slot: 0, teamSize: ctx.teamSize, tickRate: ctx.rules.tickRate, windowTicks: ctx.windowTicks, map: content.map, balance: ctx.balance, mode: content.mode, pricing: content.pricing },
  });
  const halted = (): string | null => {
    const h = host.haltReason;
    return h === null ? null : `${h.message} ${h.detail}`;
  };
  if (halted() !== null) throw new Error(`kit of ${name}: ${halted()}`);
  const result = host.onWindow(buildPlayerView(ctx, world, 0));
  if (halted() !== null) throw new Error(`kit of ${name}: ${halted()}`);
  const out: Record<string, ProgramDef> = {};
  for (const cmd of result.commands) {
    if (cmd.type !== "commit") continue;
    for (const def of cmd.build.programs ?? []) out[(def as ProgramDef).id] = JSON.parse(JSON.stringify(def)) as ProgramDef;
  }
  return out;
}

/** The Programs of every example script, by script and Program id, read from the Lua kits. */
export function loadKits(): Promise<Kits> {
  if (kitsPromise === null) {
    kitsPromise = (async () => {
      const kits: Kits = {};
      for (const name of PLAYSTYLES) kits[name] = await dumpKit(name);
      return kits;
    })();
  }
  return kitsPromise;
}

/** Checks an order against a kit: every Program it names exists, a swap replaces what an earlier step bought. */
export function orderProblems(order: Order, kit: Record<string, ProgramDef>, augments: string[]): string[] {
  const out: string[] = [];
  const owned = new Set<string>();
  for (const step of order.opening) {
    if ("augment" in step) {
      if (!augments.includes(step.augment)) out.push(`unknown Augment "${step.augment}"`);
    } else if ("replace" in step) {
      if (!kit[step.program]) out.push(`the kit has no Program "${step.program}"`);
      if (!owned.has(step.replace)) out.push(`"${step.replace}" is swapped out before it was bought`);
      owned.delete(step.replace);
      owned.add(step.program);
    } else {
      if (!kit[step.program]) out.push(`the kit has no Program "${step.program}"`);
      if (owned.has(step.program)) out.push(`"${step.program}" is bought twice`);
      owned.add(step.program);
    }
  }
  if (order.cycle.length === 0) out.push("the cycle is empty");
  for (const id of order.cycle) if (!augments.includes(id)) out.push(`unknown Augment "${id}" in the cycle`);
  return out;
}

/**
 * An order as a build a bot can play: the TypeScript tactic (`ts:<name>`), the generic script (`gen:<name>`) or
 * the script the order belongs to (`ord:<script>:<name>`). The Uplink is bought second, as the hand-written
 * orders do; where every Operative has one from the start that step is done before the match begins.
 */
export function specOf(name: string, order: Order, kit: Record<string, ProgramDef>): BuildSpec {
  const opening: Step[] = [];
  const def = (id: string): ProgramDef => {
    const d = id === "uplink" ? UPLINK : kit[id];
    if (!d) throw new Error(`order "${name}": the kit has no Program "${id}"`);
    return d;
  };
  const steps = withUplink(order.opening);
  for (const step of steps) {
    if ("augment" in step) opening.push({ augment: step.augment });
    else if ("replace" in step) opening.push({ replace: step.replace, program: def(step.program), at: step.at });
    else opening.push({ program: def(step.program) });
  }
  const buys = steps.some((s) => "program" in s && s.program === "uplink");
  return { name, idea: "a script's purchase order", opening, kit: [], plans: [order.cycle.slice()], dodge: true, uplink: buys ? "uplink" : null };
}

/**
 * The steps of an order as a bot buys them: an order with Programs buys the Uplink second, as the hand-written
 * orders do. Where every Operative holds an Uplink from the start that step is done before the match begins;
 * where it has to be bought, an order of Augments alone goes without, as the two scripts without Programs do.
 */
export function withUplink(opening: OrderStep[]): OrderStep[] {
  const out = opening.map((s) => ({ ...s }));
  const programs = out.some((s) => "program" in s);
  const has = out.some((s) => "program" in s && s.program === "uplink");
  if (programs && !has) out.splice(Math.min(1, out.length), 0, { program: "uplink" });
  return out;
}

export const ORDER_FILE = join(CONTENT_DIR, "scripts", "orders.json");

export function readOrderFile(file: string = ORDER_FILE): OrderFile {
  if (!existsSync(file)) return { note: "", madeFor: {}, orders: {} };
  return JSON.parse(readFileSync(file, "utf8")) as OrderFile;
}

/** The order a script plays with in a team of this size: the optimised one if there is one, else the hand-written one. */
export function orderFor(file: OrderFile, teamSize: number, name: string): Order {
  return file.orders[String(teamSize)]?.[name] ?? HAND_ORDERS[name];
}

function luaValue(v: unknown, indent: string): string {
  if (typeof v === "string") return JSON.stringify(v);
  if (typeof v === "number") return String(v);
  if (Array.isArray(v)) {
    if (v.every((x) => typeof x === "string")) return "{ " + v.map((x) => JSON.stringify(x)).join(", ") + " }";
    return "{\n" + v.map((x) => indent + "  " + luaValue(x, indent + "  ") + ",\n").join("") + indent + "}";
  }
  const o = v as Record<string, unknown>;
  // Step tables on one line; maps of names over several.
  const keys = Object.keys(o);
  const flat = keys.every((k) => typeof o[k] !== "object");
  const name = (k: string): string => (/^[A-Za-z_][A-Za-z0-9_]*$/.test(k) ? k : `[${JSON.stringify(k)}]`);
  if (flat) return "{ " + keys.map((k) => `${name(k)} = ${luaValue(o[k], indent)}`).join(", ") + " }";
  return "{\n" + keys.map((k) => `${indent}  ${name(k)} = ${luaValue(o[k], indent + "  ")},\n`).join("") + indent + "}";
}

/** content/scripts/common/orders.lua: the same orders as a Lua module the scripts read. */
export function ordersLua(file: OrderFile): string {
  const sizes: Record<string, Record<string, Order>> = {};
  for (const size of Object.keys(file.orders).sort()) {
    sizes[size] = {};
    for (const name of PLAYSTYLES) {
      const order = file.orders[size][name];
      if (order) sizes[size][name] = { opening: withUplink(order.opening), cycle: order.cycle };
    }
  }
  return [
    "-- Purchase orders of the example bots, by team size and bot. WRITTEN BY THE LEAGUE: do not edit by hand.",
    "--",
    "-- `npm run orders` searches, for every bot, the order of purchases that wins most under the prices in",
    "-- content/pricing.json, and writes content/scripts/orders.json and this file from it. A bot without an entry",
    "-- for its team size plays the order written in its main.lua. A step names a Program of the bot's kit by id:",
    "-- { program = id }, { augment = id }, or { replace = id, program = id, at = credits } (swap one Program for",
    "-- another once build and purse together are worth `at` Credits).",
    "return " + luaValue(sizes, ""),
    "",
  ].join("\n");
}
