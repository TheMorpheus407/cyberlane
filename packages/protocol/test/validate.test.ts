import assert from "node:assert/strict";
import { test } from "node:test";
import { FIGURES, isFigure, MAX_BUILD_MESSAGE_BYTES, MAX_CLIENT_MESSAGE_BYTES, parseClientMessage, sanitizeName, validateCommand } from "../src/index.ts";

test("validateCommand: accepts the four commands and returns fresh canonical copies", () => {
  const move = { type: "move", x: 12.5, y: -3 };
  const r = validateCommand(move);
  assert.ok(r.ok);
  assert.deepEqual(r.value, { type: "move", x: 12.5, y: -3 });
  assert.notEqual(r.value, move);
  assert.deepEqual(validateCommand({ type: "stop" }), { ok: true, value: { type: "stop" } });
  assert.deepEqual(validateCommand({ type: "attack", target: 7 }), { ok: true, value: { type: "attack", target: 7 } });
  assert.deepEqual(validateCommand({ type: "attack", target: 7, allowOwn: false }), { ok: true, value: { type: "attack", target: 7 } });
  assert.deepEqual(validateCommand({ type: "attack", target: 7, allowOwn: true }), {
    ok: true,
    value: { type: "attack", target: 7, allowOwn: true },
  });
  assert.deepEqual(validateCommand({ type: "attack", target: 7, keep: true }), { ok: true, value: { type: "attack", target: 7, keep: true } });
  const commit = validateCommand({ type: "commit", build: { augments: { weapon: 2, integrity: 0 } } });
  assert.deepEqual(commit, { ok: true, value: { type: "commit", build: { augments: { weapon: 2, integrity: 0 } } } });
});

test("validateCommand: refuses malformed and hostile commands", () => {
  const bad: unknown[] = [
    null,
    42,
    "move",
    [],
    [{ type: "move", x: 1, y: 1 }],
    {},
    { type: "fly" },
    { type: "Move", x: 1, y: 1 },
    { type: "move", x: "1", y: 1 },
    { type: "move", x: 1 },
    { type: "move", x: Infinity, y: 1 },
    { type: "move", x: NaN, y: 1 },
    { type: "move", x: 1e9, y: 1 },
    { type: "move", x: 1, y: 1, extra: true },
    { type: "stop", now: true },
    { type: "attack" },
    { type: "attack", target: 0 },
    { type: "attack", target: -4 },
    { type: "attack", target: 1.5 },
    { type: "attack", target: 2 ** 40 },
    { type: "attack", target: "7" },
    { type: "attack", target: 7, allowOwn: "yes" },
    { type: "attack", target: 7, keep: 1 },
    { type: "commit" },
    { type: "commit", build: null },
    { type: "commit", build: [] },
    { type: "commit", build: { augments: [] } },
    { type: "commit", build: { augments: { weapon: "2" } } },
    { type: "commit", build: { augments: { weapon: -1 } } },
    { type: "commit", build: { augments: { weapon: 1.5 } } },
    { type: "commit", build: { augments: { weapon: 1e6 } } },
    { type: "commit", build: { augments: { weapon: { level: 1 } } } },
    { type: "commit", build: { augments: { "": 1 } } },
    { type: "commit", build: { augments: { "a b": 1 } } },
    { type: "commit", build: { augments: JSON.parse('{"__proto__": 1}') } },
    { type: "commit", build: { augments: Object.fromEntries(Array.from({ length: 33 }, (_, i) => [`a${i}`, 1])) } },
    JSON.parse('{"type": "stop", "__proto__": {"x": 1}}'),
  ];
  for (const cmd of bad) {
    const r = validateCommand(cmd);
    assert.equal(r.ok, false, `accepted ${JSON.stringify(cmd)}`);
    if (!r.ok) assert.equal(r.code, "badCommand");
  }
});

test("parseClientMessage: accepts every message type", () => {
  const cases: [string, unknown][] = [
    ['{"t":"hello","v":1,"name":"Neo"}', { t: "hello", v: 1, name: "Neo" }],
    ['{"t":"hello","v":1,"name":"Neo","token":"abcdefghijklmnop"}', { t: "hello", v: 1, name: "Neo", token: "abcdefghijklmnop" }],
    ['{"t":"create","mode":"1v1","map":"backstreet"}', { t: "create", mode: "1v1", map: "backstreet" }],
    ['{"t":"config","mode":"4v4","map":"district"}', { t: "config", mode: "4v4", map: "district" }],
    ['{"t":"join","code":"abcd"}', { t: "join", code: "ABCD" }],
    ['{"t":"seat","seat":3}', { t: "seat", seat: 3 }],
    ['{"t":"seat","seat":null}', { t: "seat", seat: null }],
    ['{"t":"figure","figure":"lux"}', { t: "figure", figure: "lux" }],
    ['{"t":"figure","figure":"sudo"}', { t: "figure", figure: "sudo" }],
    ['{"t":"start"}', { t: "start" }],
    ['{"t":"leave"}', { t: "leave" }],
    ['{"t":"cmd","n":0,"cmd":{"type":"move","x":1,"y":2}}', { t: "cmd", n: 0, cmd: { type: "move", x: 1, y: 2 } }],
    ['{"t":"ping","c":123.5}', { t: "ping", c: 123.5 }],
    // M7: a room ticket in the hello, queues and parties
    ['{"t":"hello","v":2,"name":"Neo","ticket":"abcdefghijklmnop_-AB"}', { t: "hello", v: 2, name: "Neo", ticket: "abcdefghijklmnop_-AB" }],
    ['{"t":"hello","v":2,"name":"Neo","token":"abcdefghijklmnop","ticket":"ABCDEFGHIJKLMNOP"}', { t: "hello", v: 2, name: "Neo", token: "abcdefghijklmnop", ticket: "ABCDEFGHIJKLMNOP" }],
    ['{"t":"queue","mode":"2v2"}', { t: "queue", mode: "2v2" }],
    ['{"t":"unqueue"}', { t: "unqueue" }],
    ['{"t":"party","op":"create"}', { t: "party", op: "create" }],
    ['{"t":"party","op":"leave"}', { t: "party", op: "leave" }],
    ['{"t":"party","op":"join","code":"abcdef"}', { t: "party", op: "join", code: "ABCDEF" }],
    // Scripts in the client: the room's automation level and what a client says it runs
    ['{"t":"create","mode":"4v4","map":"district","automation":"noMovement"}', { t: "create", mode: "4v4", map: "district", automation: "noMovement" }],
    ['{"t":"config","mode":"4v4","map":"district","bots":"programs","automation":"human"}', { t: "config", mode: "4v4", map: "district", bots: "programs", automation: "human" }],
    [`{"t":"script","script":{"name":"bot-needle","level":"full","hash":"${"0a".repeat(32)}"}}`, { t: "script", script: { name: "bot-needle", level: "full", hash: "0a".repeat(32) } }],
    ['{"t":"script","script":null}', { t: "script", script: null }],
    // Protocol v9: loading progress and the word that a client is ready
    ['{"t":"loading","progress":0.25}', { t: "loading", progress: 0.25 }],
    ['{"t":"loading","progress":1}', { t: "loading", progress: 1 }],
    ['{"t":"ready"}', { t: "ready" }],
  ];
  for (const [text, expected] of cases) {
    const r = parseClientMessage(text);
    assert.ok(r.ok, `refused ${text}`);
    assert.deepEqual(r.value, expected);
  }
});

test("parseClientMessage: refuses broken, oversized and unexpected input with fixed error text", () => {
  const cases: [string, string][] = [
    ["", "badJson"],
    ["{", "badJson"],
    ["not json", "badJson"],
    ["null", "badMessage"],
    ["[]", "badMessage"],
    ['"hello"', "badMessage"],
    ["42", "badMessage"],
    ['{"t":"nope"}', "badMessage"],
    ['{"t":"__proto__"}', "badMessage"],
    ['{"t":"toString"}', "badMessage"],
    ['{"t":5}', "badMessage"],
    ['{"type":"hello"}', "badMessage"],
    ['{"t":"start","extra":1}', "badMessage"],
    ['{"t":"loading","progress":1.5}', "badMessage"],
    ['{"t":"loading","progress":"0.5"}', "badMessage"],
    ['{"t":"loading"}', "badMessage"],
    ['{"t":"ready","progress":1}', "badMessage"],
    ['{"t":"start","__proto__":{"admin":true}}', "badMessage"],
    ['{"t":"hello","v":"1","name":"x"}', "badMessage"],
    ['{"t":"hello","v":1,"name":5}', "badMessage"],
    ['{"t":"hello","v":1,"name":"x","token":"short"}', "badMessage"],
    ['{"t":"hello","v":1,"name":"x","token":"../../../../etc/passwd!!"}', "badMessage"],
    [`{"t":"hello","v":1,"name":"${"x".repeat(65)}"}`, "badMessage"],
    ['{"t":"create","mode":"../x","map":"district"}', "badMessage"],
    ['{"t":"create","mode":"4v4"}', "badMessage"],
    ['{"t":"join","code":"AB"}', "badMessage"],
    ['{"t":"join","code":"AB1D"}', "badMessage"],
    ['{"t":"join","code":"ABIO"}', "badMessage"],
    ['{"t":"seat","seat":-1}', "badMessage"],
    ['{"t":"seat","seat":1.5}', "badMessage"],
    ['{"t":"seat","seat":"1"}', "badMessage"],
    ['{"t":"figure"}', "badMessage"],
    ['{"t":"create","mode":"4v4","map":"district","automation":"everything"}', "badMessage"],
    ['{"t":"config","mode":"4v4","map":"district","automation":3}', "badMessage"],
    ['{"t":"script"}', "badMessage"],
    ['{"t":"script","script":"bot-needle"}', "badMessage"],
    [`{"t":"script","script":{"name":"Bot Needle","level":"full","hash":"${"0a".repeat(32)}"}}`, "badMessage"],
    [`{"t":"script","script":{"name":"x","level":"human","hash":"${"0a".repeat(32)}"}}`, "badMessage"],
    [`{"t":"script","script":{"name":"x","level":"constructor","hash":"${"0a".repeat(32)}"}}`, "badMessage"],
    ['{"t":"script","script":{"name":"x","level":"full","hash":"0A"}}', "badMessage"],
    [`{"t":"script","script":{"name":"x","level":"full","hash":"${"0a".repeat(32)}","files":{}}}`, "badMessage"],
    [`{"t":"script","script":{"name":"x","level":"full","hash":"${"0a".repeat(32)}"},"seat":1}`, "badMessage"],
    ['{"t":"figure","figure":"LUX"}', "badMessage"],
    ['{"t":"figure","figure":"ledger"}', "badMessage"],
    ['{"t":"figure","figure":"constructor"}', "badMessage"],
    ['{"t":"figure","figure":"__proto__"}', "badMessage"],
    ['{"t":"figure","figure":3}', "badMessage"],
    ['{"t":"figure","figure":["lux"]}', "badMessage"],
    ['{"t":"figure","figure":"lux","seat":2}', "badMessage"],
    ['{"t":"cmd","n":-1,"cmd":{"type":"stop"}}', "badMessage"],
    ['{"t":"cmd","cmd":{"type":"stop"}}', "badMessage"],
    ['{"t":"cmd","n":1,"cmd":{"type":"move","x":1e999,"y":0}}', "badCommand"],
    ['{"t":"cmd","n":1,"cmd":{"type":"teleport"}}', "badCommand"],
    ['{"t":"hello","v":2,"name":"x","ticket":"short"}', "badMessage"],
    ['{"t":"hello","v":2,"name":"x","ticket":"has spaces in it and more"}', "badMessage"],
    ['{"t":"hello","v":2,"name":"x","ticket":5}', "badMessage"],
    [`{"t":"hello","v":2,"name":"x","ticket":"${"A".repeat(65)}"}`, "badMessage"],
    ['{"t":"hello","v":2,"name":"x","account":"someone-else"}', "badMessage"],
    ['{"t":"queue"}', "badMessage"],
    ['{"t":"queue","mode":"../x"}', "badMessage"],
    ['{"t":"queue","mode":"2v2","rating":99}', "badMessage"],
    ['{"t":"unqueue","mode":"2v2"}', "badMessage"],
    ['{"t":"party"}', "badMessage"],
    ['{"t":"party","op":"kick"}', "badMessage"],
    ['{"t":"party","op":"create","code":"ABCDEF"}', "badMessage"],
    ['{"t":"party","op":"join"}', "badMessage"],
    ['{"t":"party","op":"join","code":"ABCD"}', "badMessage"],
    ['{"t":"party","op":"join","code":"ABC1EF"}', "badMessage"],
    ['{"t":"ping","c":"now"}', "badMessage"],
    ['{"t":"ping","c":1e999}', "badMessage"],
    [`{"t":"ping","c":1,"pad":"${"x".repeat(MAX_CLIENT_MESSAGE_BYTES)}"}`, "tooLarge"],
    ["[".repeat(2000) + "]".repeat(2000), "badMessage"],
  ];
  for (const [text, code] of cases) {
    const r = parseClientMessage(text);
    assert.equal(r.ok, false, `accepted ${text.slice(0, 60)}`);
    if (!r.ok) {
      assert.equal(r.code, code, `wrong code for ${text.slice(0, 60)}`);
      assert.ok(!r.detail.includes("passwd") && !r.detail.includes("admin"), "error text never echoes input");
    }
  }
});

test("sanitizeName: strips control and formatting characters, collapses whitespace, limits length", () => {
  assert.equal(sanitizeName("  Neo  ", 16, "Player"), "Neo");
  assert.equal(sanitizeName("a" + String.fromCharCode(0) + "b" + String.fromCharCode(0x202e) + "c" + String.fromCharCode(0x200b) + "d", 16, "Player"), "abcd");
  assert.equal(sanitizeName("a \n\t b", 16, "Player"), "a b");
  assert.equal(sanitizeName("", 16, "Player"), "Player");
  assert.equal(sanitizeName("\u0007\u0008", 16, "Player"), "Player");
  assert.equal(sanitizeName("x".repeat(40), 16, "Player"), "x".repeat(16));
  assert.equal(sanitizeName("😀".repeat(20), 16, "Player"), "😀".repeat(16));
  assert.equal(sanitizeName("<b>Neo</b>", 16, "Player"), "<b>Neo</b>", "HTML is escaped by the client, not mangled here");
});

// ---- M3 commands over the protocol (M2/M3 merge) ---------------------------------------------------------------

const NEEDLE = {
  id: "needle",
  name: "Needle",
  root: {
    block: "act.active",
    castTime: 0.1,
    charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 5 }] },
    cost: { block: "res.cost", bandwidth: 25 },
    do: [{ block: "del.line", range: 13, width: 1.2, speed: 26, onHit: [{ block: "dmg.direct", amount: { flat: 70, compute: 0.6 } }] }],
  },
};

test("validateCommand: accepts attackMove, cast, cancel, quote and commit with Programs as fresh copies", () => {
  assert.deepEqual(validateCommand({ type: "attackMove", x: 3, y: 4 }), { ok: true, value: { type: "attackMove", x: 3, y: 4 } });
  assert.deepEqual(validateCommand({ type: "attackMove", x: 3, y: 4, target: 9 }), { ok: true, value: { type: "attackMove", x: 3, y: 4, target: 9 } });
  assert.deepEqual(validateCommand({ type: "cast", program: "needle" }), { ok: true, value: { type: "cast", program: "needle" } });
  assert.deepEqual(validateCommand({ type: "cast", program: "lock", target: 12 }), { ok: true, value: { type: "cast", program: "lock", target: 12 } });
  assert.deepEqual(validateCommand({ type: "cast", program: "needle", x: 1.5, y: 2 }), { ok: true, value: { type: "cast", program: "needle", x: 1.5, y: 2 } });
  assert.deepEqual(validateCommand({ type: "cancel" }), { ok: true, value: { type: "cancel" } });
  const build = { augments: { weapon: 1 }, programs: [NEEDLE] };
  const q = validateCommand({ type: "quote", build });
  assert.ok(q.ok);
  assert.deepEqual(q.value, { type: "quote", build });
  const c = validateCommand({ type: "commit", build, quote: { revision: 3, cost: 412 } });
  assert.ok(c.ok);
  assert.deepEqual(c.value, { type: "commit", build, quote: { revision: 3, cost: 412 } });
  const cRefund = validateCommand({ type: "commit", build, quote: { revision: 3, cost: 0, refund: 120 } });
  assert.ok(cRefund.ok);
  assert.deepEqual(cRefund.value, { type: "commit", build, quote: { revision: 3, cost: 0, refund: 120 } });
  // A fresh copy all the way down: nothing the client sent is passed on by reference.
  const v = c.value as { build: { programs: { root: { do: unknown[] } }[] } };
  assert.notEqual(v.build.programs[0], NEEDLE);
  assert.notEqual(v.build.programs[0].root.do[0], NEEDLE.root.do[0]);
  assert.deepEqual(validateCommand({ type: "commit", build: { augments: {}, programs: [] } }), { ok: true, value: { type: "commit", build: { augments: {}, programs: [] } } });
});

test("validateCommand: refuses malformed Program commands and hostile definitions", () => {
  const deep: Record<string, unknown> = { block: "x" };
  let cur = deep;
  for (let i = 0; i < 40; i++) {
    const next: Record<string, unknown> = { block: "x" };
    cur.kid = next;
    cur = next;
  }
  const wide = Array.from({ length: 9000 }, () => 1);
  const bad: unknown[] = [
    { type: "attackMove", x: 1 },
    { type: "attackMove", x: 1, y: 2, target: 0 },
    { type: "attackMove", x: 1, y: 2, allowOwn: true },
    { type: "cast" },
    { type: "cast", program: "" },
    { type: "cast", program: "Needle" },
    { type: "cast", program: "x".repeat(40) },
    { type: "cast", program: "needle", target: -1 },
    { type: "cast", program: "needle", x: 1 },
    { type: "cast", program: "needle", x: 1, y: Infinity },
    { type: "cast", program: "needle", x: 1e9, y: 0 },
    { type: "cast", program: "needle", extra: 1 },
    { type: "cancel", now: true },
    { type: "quote" },
    { type: "quote", build: { programs: [] } },
    { type: "quote", build: { augments: {}, programs: {} } },
    { type: "commit", build: { augments: {}, programs: [{ root: {} }] } },
    { type: "commit", build: { augments: {}, programs: [{ id: "Bad Id", root: {} }] } },
    { type: "commit", build: { augments: {}, programs: [{ id: "a", root: {}, extra: 1 }] } },
    { type: "commit", build: { augments: {}, programs: [{ id: "a", name: "x" + String.fromCharCode(0x202e), root: {} }] } },
    { type: "commit", build: { augments: {}, programs: [{ id: "a", root: { block: "act.active", "bad key": 1 } }] } },
    { type: "commit", build: { augments: {}, programs: [{ id: "a", root: JSON.parse('{"block":"act.active","__proto__":{"x":1}}') }] } },
    { type: "commit", build: { augments: {}, programs: [{ id: "a", root: { block: "act.active", constructor: 1 } }] } },
    { type: "commit", build: { augments: {}, programs: [{ id: "a", root: { block: "act.active", x: null } }] } },
    { type: "commit", build: { augments: {}, programs: [{ id: "a", root: { block: "x".repeat(60) } }] } },
    { type: "commit", build: { augments: {}, programs: [{ id: "a", root: deep }] } },
    { type: "commit", build: { augments: {}, programs: [{ id: "a", root: { block: "act.active", list: wide } }] } },
    { type: "commit", build: { augments: {}, programs: Array.from({ length: 40 }, (_, i) => ({ id: `p${i}`, root: {} })) } },
    { type: "commit", build: { augments: {} }, quote: { revision: -1, cost: 1 } },
    { type: "commit", build: { augments: {} }, quote: { revision: 1, cost: "1" } },
    { type: "commit", build: { augments: {} }, quote: { revision: 1, cost: 0, refund: -1 } },
    { type: "commit", build: { augments: {} }, quote: { revision: 1, cost: 0, refund: "5" } },
    { type: "commit", build: { augments: {} }, quote: { revision: 1, cost: 1, x: 1 } },
  ];
  for (const cmd of bad) {
    const r = validateCommand(cmd);
    assert.equal(r.ok, false, `accepted ${JSON.stringify(cmd).slice(0, 120)}`);
    if (!r.ok) assert.equal(r.code, "badCommand");
  }
});

test("parseClientMessage: a build may use the larger limit, nothing else may", () => {
  const programs = Array.from({ length: 24 }, (_, i) => ({ ...NEEDLE, id: `needle-${i}` }));
  const commit = JSON.stringify({ t: "cmd", n: 1, cmd: { type: "commit", build: { augments: {}, programs } } });
  assert.ok(commit.length > MAX_CLIENT_MESSAGE_BYTES && commit.length < MAX_BUILD_MESSAGE_BYTES, `a 24-Program build is ${commit.length} bytes`);
  assert.equal(parseClientMessage(commit).ok, true);
  const quote = commit.replace('"commit"', '"quote"');
  assert.equal(parseClientMessage(quote).ok, true);
  const padMove = JSON.stringify({ t: "cmd", n: 1, cmd: { type: "move", x: 1, y: 2 }, pad: "x".repeat(MAX_CLIENT_MESSAGE_BYTES) });
  const r = parseClientMessage(padMove);
  assert.equal(r.ok, false);
  if (!r.ok) assert.equal(r.code, "tooLarge");
  const huge = JSON.stringify({ t: "cmd", n: 1, cmd: { type: "commit", build: { augments: {}, programs: [{ id: "a", name: "x".repeat(MAX_BUILD_MESSAGE_BYTES), root: {} }] } } });
  const h = parseClientMessage(huge);
  assert.equal(h.ok, false);
  if (!h.ok) assert.equal(h.code, "tooLarge");
});

test("figures: the published cast, each accepted, nothing else", () => {
  assert.equal(FIGURES.length, 10);
  assert.equal(new Set(FIGURES).size, 10);
  for (const f of FIGURES) {
    assert.ok(isFigure(f));
    const r = parseClientMessage(JSON.stringify({ t: "figure", figure: f }));
    assert.ok(r.ok && r.value.t === "figure" && r.value.figure === f, f);
  }
  for (const v of ["", " lux", "lux ", "Lux", "hasOwnProperty", "toString", null, undefined, 0, {}]) assert.equal(isFigure(v), false, String(v));
});
