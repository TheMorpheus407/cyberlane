// The sandbox against a list of known ways out. Each case is a script that tries something and reports what
// happened; none of them may reach a file, a process, the network, native code, bytecode, the host's objects,
// unbounded time or unbounded memory, and none may take the host down with it.
import assert from "node:assert/strict";
import { test } from "node:test";
import { buildPlayerView } from "@cyberlane/sim";
import { scene } from "../../sim/test/helpers.ts";
import type { ScriptHost } from "../src/index.ts";
import { lock } from "../src/index.ts";
import { bareHost, hostFor, packageOf, printed } from "./helpers.ts";

/** Runs `body` as the script's on_window once and returns the halted reason, or null. */
async function windowOnce(body: string, limits?: { instructionsPerWindow?: number; memoryBytes?: number; millisecondsPerWindow?: number }): Promise<{ host: ScriptHost; ms: number }> {
  const s = scene();
  const host = await hostFor(s, 0, `function on_window(view)\n${body}\nend`, { limits });
  assert.equal(host.haltReason, null, "the script loads");
  const started = performance.now();
  const result = host.onWindow(buildPlayerView(s.ctx, s.world, 0));
  const ms = performance.now() - started;
  assert.deepEqual(result.commands, [], "a halted window sends nothing");
  // The host stays usable: further windows are answered, with nothing.
  assert.deepEqual(host.onWindow(buildPlayerView(s.ctx, s.world, 0)).commands, []);
  return { host, ms };
}

declare const performance: { now(): number };

test("runtime: the embedded interpreter is Lua 5.4", async () => {
  const out = await printed(`
    print(_VERSION)
    print(math.type(1), math.type(1.0), 7 // 2, 7.0 // 2, 1 << 4, #utf8.char(228))
    local t <close> = setmetatable({}, { __close = function() print("closed") end })
    print(string.format("%q", 1/3))
  `);
  assert.equal(out[0], "Lua 5.4");
  // Integer subtype, floor division, bit operators, utf8 and to-be-closed variables: all 5.3 or 5.4 features;
  // <close> and the hexadecimal float of %q exist only in 5.4.
  assert.equal(out[1], "integer\tfloat\t3\t3.0\t16\t2");
  assert.equal(out[2], "0x1.5555555555555p-2");
  assert.equal(out[3], "closed");
});

test("standard library: exactly the listed names are there", async () => {
  const out = await printed(`
    local names = {}
    for k, v in pairs(_G) do
      if type(v) == "table" and k ~= "_G" then
        for k2 in pairs(v) do names[#names + 1] = k .. "." .. k2 end
      else
        names[#names + 1] = k
      end
    end
    table.sort(names)
    for i = 1, #names, 8 do print(table.concat(names, " ", i, math.min(#names, i + 7))) end
  `);
  const expected = [
    "_G _VERSION assert collectgarbage",
    "coroutine.close coroutine.create coroutine.isyieldable coroutine.resume coroutine.running coroutine.status coroutine.wrap coroutine.yield",
    "error getmetatable ipairs",
    "math.abs math.acos math.asin math.atan math.ceil math.cos math.deg math.exp math.floor math.fmod math.huge math.log math.max math.maxinteger math.min math.mininteger math.modf math.pi math.rad math.random math.randomseed math.sin math.sqrt math.tan math.tointeger math.type math.ult",
    "next pairs pcall print rawequal rawget rawlen rawset require select setmetatable",
    "string.byte string.char string.find string.format string.len string.lower string.pack string.packsize string.rep string.reverse string.sub string.unpack string.upper",
    "table.concat table.insert table.move table.pack table.remove table.sort table.unpack",
    "tonumber tostring type",
    "utf8.char utf8.charpattern utf8.codepoint utf8.codes utf8.len utf8.offset",
    "xpcall",
  ].join(" ");
  assert.equal(out.join(" "), expected);
});

const ABSENT = [
  "io",
  "os",
  "debug",
  "package",
  "dofile",
  "loadfile",
  "load",
  "loadstring",
  "string.dump",
  "string.gsub",
  "string.match",
  "string.gmatch",
  "math.randomseed and nil",
  '("x").dump',
  '("x").gsub',
  "_G.io",
  "_ENV.os",
  "rawget(_G, 'debug')",
  "coroutine.debug",
  "getmetatable('') or nil",
];

test("escape: files, processes, the debug library, loaders and bytecode are not reachable", async () => {
  const out = await printed(ABSENT.map((expr) => `print(${JSON.stringify(expr)}, tostring(${expr}))`).join("\n"));
  for (let i = 0; i < ABSENT.length; i++) assert.equal(out[i], `${ABSENT[i]}\tnil`);
});

test("escape: require gives only declared modules and the helper library", async () => {
  const out = await printed(
    `
    for _, name in ipairs({ "io", "os", "debug", "package", "ffi", "socket", "undeclared", "cyberlane.nothing", "../main" }) do
      local ok, why = pcall(require, name)
      print(name, ok, (string.find(tostring(why), "not part of this script package")) ~= nil)
    end
    print(type(require("cyberlane")), type(require("cyberlane.geometry")), require("mine").value, require("deep.er").value)
    print(require("mine") == require("mine"))
  `,
    { modules: { "mine.lua": "return { value = 7 }", "deep/er.lua": "return { value = 8 }" } },
  );
  for (let i = 0; i < 9; i++) assert.match(out[i], /\tfalse\ttrue$/, out[i]);
  assert.equal(out[9], "table\ttable\t7\t8");
  assert.equal(out[10], "true");
});

test("escape: a precompiled chunk is refused when the package is locked", () => {
  const pkg = packageOf("\x1bLuaT\0\x19\x93\r\n\x1a\n");
  assert.throws(() => lock(pkg), /precompiled chunk/);
  const mod = packageOf("return 1", { modules: { "m.lua": "\x1bLua" } });
  assert.throws(() => lock(mod), /precompiled chunk/);
});

test("escape: the text metatable cannot be read or replaced, and text methods are the sandbox's", async () => {
  const out = await printed(`
    print(getmetatable(""))
    print(pcall(setmetatable, "", {}))
    print(pcall(function() return ("aaaa"):rep(1e7) end))
    print(("a.b"):find(".", 1), ("a.b"):find("%a"))
    print(pcall(string.rep, "x", 1e12))
  `);
  assert.equal(out[0], "false");
  assert.match(out[1], /^false\t/);
  assert.match(out[2], /^false\t.*larger than 1 MB/);
  assert.equal(out[3], "2\tnil", "find searches plain text: a dot is a dot, %a is not a class");
  assert.match(out[4], /^false\t/);
});

test("escape: nothing of the host is inside the Lua state", async () => {
  const out = await printed(`
    local seen, kinds = {}, {}
    local function walk(v, depth)
      local t = type(v)
      kinds[t] = true
      if t ~= "table" or seen[v] or depth > 8 then return end
      seen[v] = true
      for k, x in pairs(v) do walk(k, depth + 1) walk(x, depth + 1) end
      local mt = getmetatable(v)
      if type(mt) == "table" then walk(mt, depth + 1) end
    end
    function on_window(view)
      walk(_G, 0)
      walk(require("cyberlane"), 0)
      walk(view, 0)
      local list = {}
      for k in pairs(kinds) do list[#list + 1] = k end
      table.sort(list)
      print(table.concat(list, " "))
    end
  `);
  // No userdata and no light userdata: there is no host object to hold on to.
  assert.equal(out[0], "boolean function number string table");
});

test("escape: view tables that are reused between windows are read-only", async () => {
  const out = await printed(`
    function on_window(view)
      print(pcall(function() view.self.build.augments.weapon = 99 end))
      print(pcall(function() view.players[1].build.programs[1] = {} end))
      print(pcall(setmetatable, view.self.build, {}))
      local mine = require("cyberlane").build()
      mine.augments.weapon = 3
      print(mine.augments.weapon, view.self.build.augments.weapon)
    end
  `);
  assert.match(out[0], /^false\t.*read-only/);
  assert.match(out[1], /^false\t.*read-only/);
  assert.match(out[2], /^false\t/);
  assert.equal(out[3], "3\t0", "a copy can be changed and leaves the view alone");
});

const LOOPS: [string, string][] = [
  ["a plain endless loop", "while true do end"],
  ["shielded by pcall", "while true do pcall(function() while true do end end) end"],
  ["nested pcall", "pcall(function() while true do pcall(function() while true do end end) end end) while true do end"],
  ["inside a coroutine", "local co = coroutine.wrap(function() while true do pcall(function() while true do end end) end end) while true do pcall(co) end"],
  ["many coroutines", "while true do local co = coroutine.create(function() while true do end end) coroutine.resume(co) end"],
  ["in an error handler", "xpcall(function() error('x') end, function() while true do end end) while true do end"],
  ["in a comparator", "local t = {} for i = 1, 100 do t[i] = i end table.sort(t, function(a, b) while true do end end)"],
  ["in a metamethod", "local t = setmetatable({}, { __index = function(t, k) while true do end end }) local x = t.a"],
  ["in a to-be-closed variable", "local x <close> = setmetatable({}, { __close = function() while true do end end }) while true do end"],
  ["in a handler after the budget error", "xpcall(function() while true do end end, function() while true do end end)"],
  ["in __tostring of an error", "error(setmetatable({}, { __tostring = function() while true do end end }))"],
  ["recursion without end", "local function f() return f() end f()"],
  ["a goto loop", "::top:: goto top"],
];

for (const [name, body] of LOOPS) {
  test(`budget: ${name} is stopped`, async () => {
    const { host, ms } = await windowOnce(body, { instructionsPerWindow: 200_000 });
    assert.ok(host.haltReason, "halted");
    assert.ok(host.haltReason.kind === "budget" || name === "in __tostring of an error", `kind ${host.haltReason.kind}: ${host.haltReason.detail}`);
    assert.match(host.haltReason.message, /instructions|error/);
    assert.ok(ms < 2000, `stopped in ${ms.toFixed(0)} ms`);
  });
}

test("budget: finalizers, which Lua would run outside the budget, are refused", async () => {
  const { host } = await windowOnce("setmetatable({}, { __gc = function() while true do end end })");
  assert.equal(host.haltReason?.kind, "error");
  assert.match(host.haltReason?.detail ?? "", /__gc is not available to scripts/);
  // Adding the field after the metatable was set has no effect in Lua: the loop below ends by itself.
  const later = await windowOnce("for i = 1, 2000 do local mt = {} setmetatable({}, mt) mt.__gc = function() while true do end end end collectgarbage('count')");
  assert.equal(later.host.haltReason, null);
});

test("budget: a script that swallows the budget error and returns is halted all the same", async () => {
  const { host } = await windowOnce("pcall(function() while true do end end)", { instructionsPerWindow: 100_000 });
  assert.equal(host.haltReason?.kind, "budget");
});

test("budget: a window inside the budget is not disturbed, and the count is deterministic", async () => {
  const body = "local n = 0 for i = 1, 20000 do n = n + i end";
  const a = await windowOnce(body, { instructionsPerWindow: 500_000 });
  const b = await windowOnce(body, { instructionsPerWindow: 500_000 });
  assert.equal(a.host.haltReason, null);
  assert.equal(a.host.stats.instructionsLast, b.host.stats.instructionsLast);
  // Two VM instructions per turn of the loop, counted in steps of a thousand.
  assert.ok(a.host.stats.instructionsLast >= 40000 && a.host.stats.instructionsLast <= 45000, String(a.host.stats.instructionsLast));
});

test("determinism: table order and addresses do not follow the program's path", async () => {
  // The runtime copies the path of the running program into its memory. Unpinned, a longer path shifts every
  // address in the Lua state, and with the addresses the hash seed and the order of `pairs`. (The browser's
  // language is the other such input; scripts/browser-check.ts compares a whole match across the two.)
  const probe = `
    local t = {}
    for i = 1, 60 do t["key" .. (i * 7919) % 1009] = i end
    local order = {}
    for k in pairs(t) do order[#order + 1] = k end
    print(table.concat(order, ","))
    print(tostring({}), tostring(print))`;
  const here = await printed(probe);
  const path = process.argv[1];
  process.argv[1] = "/somewhere/else/entirely/with/a/path/that/is/a/good/deal/longer/than/this/one/was/before/main.ts";
  let there: string[];
  try {
    there = await printed(probe);
  } finally {
    process.argv[1] = path;
  }
  assert.deepEqual(there, here);
});

test("time: few instructions can take long, and only the optional time limit ends that", async () => {
  // Sorting a hundred thousand numbers is one VM instruction. A thousand such sorts stay far inside the
  // instruction budget and take seconds.
  const slow = `
    local t = {}
    for i = 1, 100000 do t[i] = (i * 7919) % 100003 end
    for round = 1, 1000 do
      for i = 1, 100000, 997 do t[i] = (t[i] * 31 + round) % 100003 end
      table.sort(t)
    end
    print("done")`;
  const limited = await windowOnce(slow, { millisecondsPerWindow: 300 });
  assert.equal(limited.host.haltReason?.kind, "budget");
  assert.match(limited.host.haltReason?.message ?? "", /longer than 300 ms in one command window/);
  assert.ok(limited.host.stats.instructionsLast < 2_000_000, "the instruction budget was not what stopped it");
  assert.ok(limited.ms >= 300 && limited.ms < 5000, `stopped after ${limited.ms.toFixed(0)} ms`);
  // The same limit leaves a script alone that is merely busy.
  const busy = await windowOnce("local n = 0 for i = 1, 400000 do n = n + i end", { millisecondsPerWindow: 5000 });
  assert.equal(busy.host.haltReason, null);
  // And it cannot be swallowed either.
  const caught = await windowOnce(`pcall(function() ${slow} end) print("still here")`, { millisecondsPerWindow: 300 });
  assert.equal(caught.host.haltReason?.kind, "budget");
});

test("budget: loading the package and on_start have their own budget", async () => {
  const host = await bareHost("while true do end", { limits: { instructionsAtStart: 300_000 } });
  assert.equal(host.haltReason?.kind, "budget");
  assert.equal(host.haltReason?.tick, -1);
  const host2 = await bareHost("function on_start() while true do end end", { limits: { instructionsAtStart: 300_000 } });
  assert.equal(host2.haltReason?.kind, "budget");
});

const HOGS: [string, string][] = [
  ["a growing table", "local t = {} while true do t[#t + 1] = { #t } end"],
  ["texts that double", "local s = 'x' while true do s = s .. s end"],
  ["many long texts", "local t = {} while true do t[#t + 1] = string.rep('x', 100000) .. #t end"],
  ["a hog that swallows the error", "local t = {} while true do pcall(function() while true do t[#t + 1] = { #t } end end) end"],
  ["a huge concat", "local t = {} local s = string.rep('x', 1000000) for i = 1, 200 do t[i] = s end local u = table.concat(t)"],
];

for (const [name, body] of HOGS) {
  test(`memory: ${name} is stopped at the limit`, async () => {
    const limit = 8 * 1024 * 1024;
    const { host, ms } = await windowOnce(body, { memoryBytes: limit, instructionsPerWindow: 50_000_000 });
    assert.ok(host.haltReason, "halted");
    assert.ok(host.haltReason.kind === "memory" || host.haltReason.kind === "budget", `kind ${host.haltReason.kind}`);
    assert.ok(host.stats.memoryPeakBytes <= limit, `peak ${host.stats.memoryPeakBytes}`);
    assert.ok(ms < 5000, `stopped in ${ms.toFixed(0)} ms`);
  });
}

test("crash: an error in the script halts it with the place and a stack trace", async () => {
  const { host } = await windowOnce("local t = nil\nreturn t.x");
  assert.equal(host.haltReason?.kind, "error");
  assert.match(host.haltReason?.detail ?? "", /main:3: attempt to index a nil value/);
  assert.match(host.haltReason?.detail ?? "", /stack traceback/);
  assert.equal(host.haltReason?.message, "The script stopped with an error.");
});

test("crash: odd error values, deep recursion and runaway output do not take the host down", async () => {
  for (const body of [
    "error({})",
    "error(nil)",
    "error(setmetatable({}, { __tostring = function() error('again') end }))",
    "local function f() return 1 + f() end f()",
    "local function f() pcall(f) end f() error('after')",
    "local cl = require('cyberlane') for i = 1, 200000 do cl.send({ type = 'move', x = i, y = i }) end",
    "require('cyberlane').send({ type = 'move', x = 0/0, y = 1 })",
    "require('cyberlane').move('a', 2)",
    "error(string.rep('x', 900000))",
    "local t = {} t.t = t require('cyberlane').send({ type = 'commit', build = t })",
    "coroutine.wrap(function() error('inside') end)()",
  ]) {
    const { host } = await windowOnce(body);
    // Halted by the script's own error, or by the budget if the script got that far first: never a failure of
    // the runtime or of the host.
    const kind = host.haltReason?.kind;
    assert.ok(kind === "error" || kind === "budget", body + " -> " + JSON.stringify(host.haltReason));
    assert.ok((host.haltReason?.detail.length ?? 0) < 5000, "the error text is cut");
  }
});

test("crash: a syntax error or a failing module is reported at the start", async () => {
  const a = await bareHost("this is not lua");
  assert.equal(a.haltReason?.kind, "error");
  assert.match(a.haltReason?.detail ?? "", /main:1:/);
  const b = await bareHost("require('broken')", { modules: { "broken.lua": "local x = = 2" } });
  assert.match(b.haltReason?.detail ?? "", /broken:1:/);
  const c = await bareHost("require('a')", { modules: { "a.lua": "return require('b')", "b.lua": "return require('a')" } });
  assert.match(c.haltReason?.detail ?? "", /require each other in a circle/);
});

test("determinism: the same script, seed and views give the same random numbers and table order", async () => {
  const main = `
    math.randomseed(42)
    local t = {}
    for _, k in ipairs({ "alpha", "beta", "gamma", "delta", "epsilon", "zeta", "eta", "theta" }) do t[k] = math.random(1000) end
    local keys = {}
    for k, v in pairs(t) do keys[#keys + 1] = k .. "=" .. v end
    print(table.concat(keys, ","))
    print(pcall(math.randomseed))
  `;
  const a = await printed(main);
  const b = await printed(main);
  assert.equal(a[0], b[0]);
  assert.match(a[1], /^false\t/, "seeding from the clock is not available");
  const c = await printed("print(math.random(1000000))", { seed: 5 });
  const d = await printed("print(math.random(1000000))", { seed: 5 });
  const e = await printed("print(math.random(1000000))", { seed: 6 });
  assert.equal(c[0], d[0]);
  assert.notEqual(c[0], e[0]);
});

test("lock: the package is hashed, and the hash follows every part of it", () => {
  const base = lock(packageOf("print(1)", { modules: { "m.lua": "return 1" } }), { lane: "top" });
  assert.match(base.hash, /^[0-9a-f]{64}$/);
  assert.equal(lock(packageOf("print(1)", { modules: { "m.lua": "return 1" } }), { lane: "top" }).hash, base.hash);
  assert.notEqual(lock(packageOf("print(2)", { modules: { "m.lua": "return 1" } }), { lane: "top" }).hash, base.hash, "main file");
  assert.notEqual(lock(packageOf("print(1)", { modules: { "m.lua": "return 2" } }), { lane: "top" }).hash, base.hash, "module");
  assert.notEqual(lock(packageOf("print(1)", { modules: { "m.lua": "return 1" } }), { lane: "bottom" }).hash, base.hash, "parameters");
  assert.notEqual(lock(packageOf("print(1)", { modules: { "m.lua": "return 1" }, level: "base" }), { lane: "top" }).hash, base.hash, "manifest");
  assert.ok(Object.isFrozen(base) && Object.isFrozen(base.modules) && Object.isFrozen(base.manifest));
});

test("lock: a package with undeclared, missing or misnamed parts is refused with every reason", () => {
  const bad = { manifest: { name: "Bad Name", api: 7, automation: "everything", modules: ["../x.lua", "cyberlane/geometry.lua", "gone.lua"] }, files: { "main.lua": "", "extra.lua": "" } };
  let problems: string[] = [];
  try {
    lock(bad as never);
  } catch (err) {
    problems = (err as { problems: string[] }).problems;
  }
  const text = problems.join("\n");
  assert.match(text, /"name" must be/);
  assert.match(text, /"api" must be 1/);
  assert.match(text, /"automation" must be one of base, noMovement, full/);
  assert.match(text, /"\.\.\/x\.lua" is not a valid file name/);
  assert.match(text, /belongs to the host's helper library/);
  assert.match(text, /"gone\.lua" is declared in the manifest but is not in the package/);
  assert.match(text, /"extra\.lua" is in the package but not declared/);
});

test("lock: nothing can be loaded after the start", async () => {
  // The host offers no way to add code to a running script, and the script cannot compile text itself.
  const out = await printed(`
    print(load, loadstring, dofile)
    print(pcall(require, "later"))
  `);
  assert.equal(out[0], "nil\tnil\tnil");
  assert.match(out[1], /^false\t.*not part of this script package/);
});
