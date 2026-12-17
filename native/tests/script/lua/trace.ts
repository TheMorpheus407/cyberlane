// Writes traces of the TypeScript script host at the level of its Lua state, for native/script's LuaVm to replay
// (native/tests/script/vm.test.cpp, README.md here). A trace is one JSON object per line, one line per operation on
// a LuaVm: made, its memory limit set, Lua compiled, the host function and the view reader registered, a budget begun,
// a call with its arguments (texts, integers, packet bytes, references) and what came back (the text, the kind and
// message of a failure, the instructions used, the host function's requests and replies in between).
//
//   node native/tests/script/lua/trace.ts cases <out.jsonl>                      Lua snippets on a bare state
//   node native/tests/script/lua/trace.ts stream <stream.jsonl[.xz]> <out.jsonl> [windows]
//                                                                                a script seat of the oracle, played
//                                                                                through the real ScriptHost
//   node native/tests/script/lua/trace.ts schema <out.json>                      the schema the view reader reads
//
// Run from the repository root with its node_modules. Nothing in packages/ is changed: LuaVm's methods are wrapped.
import { execFileSync } from "node:child_process";
import { readFileSync, writeFileSync } from "node:fs";
import { LuaVm } from "../../../../packages/script-host/src/vm.ts";
import * as host from "../../../../packages/script-host/src/host.ts";
import { loadScript } from "../../../../packages/script-host/src/node.ts";
import { EVENTS, VIEW } from "../../../../packages/script-host/src/schema.ts";

type Line = Record<string, unknown>;
const lines: Line[] = [];
let current: Line[] | null = null;

const b64 = (bytes: Uint8Array): string => Buffer.from(bytes).toString("base64");
function arg(a: unknown): unknown {
  if (typeof a === "string") return { s: a };
  if (typeof a === "number") return { n: a };
  if (a instanceof Uint8Array) return { b: b64(a) };
  if (Array.isArray(a)) return { p: a.map((x) => b64(x as Uint8Array)) };
  return { r: (a as { ref: number }).ref };
}

// ---- the wrapping ---------------------------------------------------------------------------------------------------

const proto = LuaVm.prototype as unknown as Record<string, (...args: unknown[]) => unknown>;
const originalCreate = LuaVm.create.bind(LuaVm);
(LuaVm as unknown as { create: unknown }).create = async (options: { memoryBytes: number }) => {
  const vm = await originalCreate(options as never);
  lines.push({ op: "create", memoryBytes: options.memoryBytes });
  let limit = (vm as unknown as { memoryLimit: number }).memoryLimit;
  Object.defineProperty(vm, "memoryLimit", {
    get: () => limit,
    set: (v: number) => {
      limit = v;
      lines.push({ op: "limit", bytes: v });
    },
  });
  return vm;
};
for (const name of ["compile", "hostFunction", "viewDecoder", "setTraceback", "beginBudget", "charge", "call"]) {
  const original = proto[name];
  proto[name] = function (this: { instructions: number }, ...args: unknown[]) {
    if (name === "charge") {
      current?.push({ charge: args[0] });
      return original.apply(this, args);
    }
    if (name === "hostFunction") {
      const fn = args[0] as (op: string, a: string) => Uint8Array;
      const ref = original.call(this, (op: string, a: string) => {
        const reply = fn(op, a);
        current?.push({ host: { op, arg: a, reply: b64(reply) } });
        return reply;
      });
      lines.push({ op: "hostFunction", ref });
      return ref;
    }
    if (name === "call") {
      const outer = current;
      current = [];
      // The arguments are taken before the call: the host function reuses the packet buffers while it runs.
      const recorded = (args[1] as unknown[]).map(arg);
      const result = original.apply(this, args) as Record<string, unknown>;
      lines.push({ op: "call", fn: args[0], args: recorded, keep: args[2] === true, result, instructions: this.instructions, memory: (this as unknown as { memoryUsed: number }).memoryUsed, events: current });
      current = outer;
      return result;
    }
    let result: unknown;
    try {
      result = original.apply(this, args);
    } catch (err) {
      lines.push({ op: name, args: args.map((a) => (typeof a === "string" || typeof a === "number" ? a : null)), error: (err as Error).message });
      throw err;
    }
    lines.push({ op: name, args: args.map((a) => (typeof a === "string" || typeof a === "number" ? a : null)), result: result ?? null });
    return result;
  };
}

// ---- what is traced -------------------------------------------------------------------------------------------------

/** A snippet on a bare state: compiled, called once inside `budget`, with an optional memory limit. */
interface Case {
  name: string;
  source: string;
  budget?: number;
  memory?: number;
  /** What may differ natively and is therefore not compared: the instructions (a memory limit is reached earlier with 64-bit objects). */
  skip?: string[];
}

const LCG = "local seed = 12345 local function rnd() seed = (seed * 1103515245 + 12345) % 2147483648 return seed / 2147483648 end";

const CASES: Case[] = [
  { name: "version and number subtypes", source: `return table.concat({_VERSION, math.type(1), math.type(1.0), tostring(7 // 2), tostring(7.0 // 2), tostring(2^53), tostring(-0.0), tostring(1e15), tostring(1e16), tostring(0.1), tostring(1/3), tostring(math.huge), tostring(-math.huge), tostring(math.maxinteger + 1), tostring(1 << 63), tostring(-7 // 2), tostring(-7 % 3), tostring(-7.5 % 2), tostring(math.tointeger(3.0)), tostring("0x10" + 0), tostring("1e2" + 0), tostring(10 / 2), tostring(3 | 5), tostring(math.ult(1, -1))}, " ")` },
  { name: "string keys are walked in the order of the WebAssembly build", source: `local out = {} for n = 1, 60 do local t = {} for i = 1, n do t["k" .. i .. "x"] = i end local o = {} for k in pairs(t) do o[#o + 1] = k end out[#out + 1] = table.concat(o, ",") end
local words = {"attackRange","vision","healPower","plating","firewall","rechargeHaste","critChance","integrityRegen","lifesteal","compute","projectileSpeed","techPen","energyRegen","energy","mobility","kineticPen","fireRate","bandwidthRegen","chassis","bandwidth","weapon","resilience","integrity","type","x","y","targetId","program","build","quote","revision","cost","refund"}
local t = {} for _, w in ipairs(words) do t[w] = 0 end local o = {} for k in pairs(t) do o[#o + 1] = k end out[#out + 1] = table.concat(o, ",")
local m = {} for i = 1, 200 do m[i * 1.5] = i m[-i] = i m[tostring(i)] = i end local o2 = {} for k in pairs(m) do o2[#o2 + 1] = tostring(k) end out[#out + 1] = table.concat(o2, ",")
return table.concat(out, "\\n")` },
  { name: "math is musl's", source: `${LCG}
local f = string.format local out = {}
for n = 8, 40, 4 do for i = 0, n - 1 do local a = i * 2 * math.pi / n out[#out + 1] = f("%a %a", math.cos(a), math.sin(a)) end end
for i = 1, 800 do local x = (rnd() - 0.5) * 10 ^ math.floor(rnd() * 8 - 2) local y = rnd() * 4 - 2
  out[#out + 1] = f("%a %a %a %a %a %a %a %a %a %a %a %a %a %a %a", math.sin(x), math.cos(x), math.tan(x), math.asin(y / 2), math.acos(y / 2), math.atan(x), math.atan(y, x), math.exp(y * 30), math.log(math.abs(x)), math.log(math.abs(x), 2), math.log(math.abs(x), 10), math.abs(x) ^ y, x ^ 3, math.sqrt(math.abs(x)), math.fmod(x, y)) end
return table.concat(out, "\\n")` },
  { name: "formatting", source: `local f = string.format return table.concat({f("%d %5.2f %g %.14g %e %x %X %o %c %q %s %10.3s|", 42, 3.14159, 1e20, 2/3, 12345.678, 255, 255, 8, 65, "a\\nb\\0c", "x", "abcdef"), f("%.3f %.0f %.17g %g %g", 2.0005, 0.5, 0.1, 1e-5, 123456789), f("%5d|%-5d|%05d", 7, 7, 7), tostring(1e100), tostring(2^63), tostring(-2^63), f("%a", 0.1), tostring(tonumber("  12  ")), tostring(tonumber("1e")), tostring(tonumber("ff", 16)), tostring(tonumber("z", 36))}, " ")` },
  { name: "a loop that never ends runs into its budget", source: "local i = 0 while true do i = i + 1 end", budget: 100000 },
  { name: "a budget error caught by pcall still ends the call", source: "local n = 0 for k = 1, 5 do pcall(function() while true do n = n + 1 end end) end return 'survived'", budget: 200000 },
  { name: "a budget inside a coroutine", source: "local co = coroutine.wrap(function() local x = 0 while true do x = x + 1 if x % 1000 == 0 then coroutine.yield(x) end end end) local s = 0 while true do s = s + co() end", budget: 150000 },
  { name: "memory beyond the limit", source: "local t = {} for i = 1, 1e8 do t[i] = { i, i, i } end", budget: 1e9, memory: 4 * 1024 * 1024, skip: ["instructions"] },
  { name: "an error with a text", source: "local function f(x) if x > 3 then error('boom at ' .. x) end return f(x + 1) end f(1)" },
  { name: "an error that is no text", source: "error({ code = 7 })" },
  { name: "an error from the runtime", source: "local t = nil return t.x" },
  { name: "the stack overflows", source: "local function f(n) return f(n + 1) + 1 end return f(1)", budget: 1e8 },
  { name: "the C stack overflows", source: "local function f(n) return pcall(f, n + 1) end f(1)", budget: 1e8 },
  // Sorting more than 100 elements may pick a pivot from the clock (ltablib.c, l_randomizePivot) when a partition comes
  // out unbalanced: then the number of comparisons, and with it the instructions, varies from run to run already in
  // the WebAssembly build. Natively the pivot does not depend on the clock (cl_luaconf.h).
  { name: "sorting and table functions", source: "local t = {} for i = 1, 20000 do t[i] = (i * 7919) % 10007 end table.sort(t) table.sort(t, function(a, b) return a > b end) local c = table.concat(t, ',', 1, 50) table.insert(t, 1, -1) table.remove(t, 5) return c .. ' ' .. #t .. ' ' .. table.unpack(t, 1, 1)", budget: 1e8, skip: ["instructions"] },
  { name: "sorting a hundred elements counts as instructions", source: "local t = {} for i = 1, 100 do t[i] = (i * 7919) % 101 end table.sort(t, function(a, b) return a > b end) return table.concat(t, ',')", budget: 1e8 },
  { name: "strings: rep, sub, byte, char, find, upper", source: "local s = string.rep('ab', 1000, ',') return #s .. s:sub(-10) .. s:byte(3) .. string.char(72, 105) .. tostring(s:find('b,a', 1, true)) .. ('Grüße'):upper() .. #'Grüße' .. utf8.len('Grüße') .. utf8.char(8203, 128578)" },
  { name: "random with a seed", source: "math.randomseed(330042) local out = {} for i = 1, 50 do out[#out + 1] = math.random(1, 100) out[#out + 1] = string.format('%a', math.random()) end out[#out + 1] = math.random(0) return table.concat(out, ' ')" },
  { name: "compiling fails", source: "local x = = 1", },
];

async function runCases(): Promise<void> {
  for (const c of CASES) {
    lines.push({ op: "case", name: c.name, skip: c.skip ?? [] });
    const vm = await LuaVm.create({ memoryBytes: 64 * 1024 * 1024 });
    if (c.memory !== undefined) (vm as unknown as { memoryLimit: number }).memoryLimit = c.memory;
    vm.beginBudget(c.budget ?? 2_000_000);
    let fn: number;
    try {
      fn = vm.compile(c.source, "=case");
    } catch {
      continue;
    }
    vm.call(fn, []);
  }
}

function readLines(path: string): string[] {
  const text = path.endsWith(".xz") ? execFileSync("xz", ["-dc", path], { maxBuffer: 1 << 30 }).toString("utf8") : readFileSync(path, "utf8");
  return text.split("\n").filter((l) => l.length > 0);
}

async function runStream(path: string, limit: number): Promise<void> {
  const all = readLines(path);
  const head = JSON.parse(all[0]) as { start: Record<string, unknown> | null; seat: number; recording: string };
  if (!head.start) throw new Error(`${path} is not the stream of a script seat`);
  const start = head.start;
  lines.push({ op: "stream", recording: head.recording, seat: head.seat, package: start.package, hash: start.hash });
  const runtime = await host.createRuntime();
  const script = host.startScriptHost(runtime, { ...start, package: loadScript(start.package as string) } as never);
  if (script.hash !== start.hash) throw new Error(`the package locks to ${script.hash}, the stream says ${start.hash}`);
  let windows = 0;
  let same = 0;
  for (const text of all.slice(1)) {
    if (windows >= limit) break;
    const w = JSON.parse(text) as { view: unknown; delivered?: unknown[]; manual?: unknown[]; commands: unknown[] };
    for (const e of w.delivered ?? []) script.deliver(e as never);
    for (const c of w.manual ?? []) script.noteManual(c as never);
    const result = script.onWindow(w.view as never);
    const expected = JSON.stringify(w.commands.filter((c) => !(w.manual ?? []).some((m) => JSON.stringify(m) === JSON.stringify(c))));
    if (JSON.stringify(result.commands) === expected) same++;
    windows++;
  }
  console.error(`${path}: ${windows} windows, the TypeScript host answered ${same} of them as recorded`);
}

const [mode, a, b, c] = process.argv.slice(2);
if (mode === "cases") {
  await runCases();
  writeFileSync(a, lines.map((l) => JSON.stringify(l)).join("\n") + "\n");
} else if (mode === "stream") {
  await runStream(a, c ? Number(c) : Infinity);
  writeFileSync(b, lines.map((l) => JSON.stringify(l)).join("\n") + "\n");
} else if (mode === "schema") {
  writeFileSync(a, JSON.stringify({ view: VIEW, events: EVENTS }) + "\n");
} else {
  console.error("usage: node trace.ts cases <out> | stream <stream> <out> [windows] | schema <out>");
  process.exit(2);
}
