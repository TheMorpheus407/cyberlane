// The view as a script receives it, against the view the rules core builds: every field arrives, with the same
// value, and the schema knows every field the core sends. When the core gains a field, the second test names
// it; adding one line to src/schema.ts is the whole change.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { createBot } from "@cyberlane/botclient";
import type { PlayerView } from "@cyberlane/sim";
import { buildPlayerView, createContext, createWorld, step, submitCommand, teamName } from "@cyberlane/sim";
import { loadBalance, loadMap, loadModes } from "../../sim/test/helpers.ts";
import { generate } from "../scripts/embed-lua.ts";
import { createScriptHost, EVENTS, STRUCTS, unknownFields } from "../src/index.ts";
import type { ScriptInit } from "../src/index.ts";

/** The same text the Lua side writes for a value: sorted keys, numbers with six decimals. */
function dump(v: unknown): string {
  if (v === null || v === undefined) return "nil";
  if (typeof v === "number") return v.toFixed(6);
  if (typeof v !== "object") return String(v);
  const obj = v as Record<string, unknown>;
  const keys: string[] = [];
  if (Array.isArray(v)) for (let i = 0; i < v.length; i++) keys.push(String(i + 1));
  else for (const k of Object.keys(obj)) if (obj[k] !== null && obj[k] !== undefined) keys.push(k);
  keys.sort();
  return "{" + keys.map((k) => k + "=" + dump(Array.isArray(v) ? v[Number(k) - 1] : obj[k])).join(",") + "}";
}

const DUMPER = `
local function dump(v)
  local t = type(v)
  if t == "table" then
    local keys = {}
    for k in pairs(v) do keys[#keys + 1] = tostring(k) end
    table.sort(keys)
    local parts = {}
    for i = 1, #keys do
      local k = keys[i]
      local x = v[k]
      if x == nil then x = v[tonumber(k)] end
      parts[i] = k .. "=" .. dump(x)
    end
    return "{" .. table.concat(parts, ",") .. "}"
  elseif t == "number" then
    return string.format("%.6f", v)
  end
  return tostring(v)
end
local HOST_MADE = { status = true, blocked = true, ping = true, say = true }
function on_window(view)
  -- Events the host makes itself are not in the core's view; they are left out of the comparison.
  local events = {}
  for i = 1, #view.events do
    if not HOST_MADE[view.events[i].type] then events[#events + 1] = view.events[i] end
  end
  view.events = events
  local text = dump(view)
  for i = 1, #text, 450 do print(string.sub(text, i, i + 449)) end
end
`;

interface Running {
  views(seat: number): PlayerView;
  advance(): void;
  init(seat: number): ScriptInit;
  over(): boolean;
}

/** A match of the build bots, window by window. */
function match(mapId: string, modeId: string, types: string[]): Running {
  const map = loadMap(mapId);
  const mode = loadModes()[modeId];
  const ctx = createContext(map, loadBalance(), mode);
  const world = createWorld(ctx, 7);
  const lanes = (mode.defaultBots ?? []).map((b) => b.lane);
  const init = (seat: number): ScriptInit => ({
    seat,
    team: teamName(world.players[seat].team),
    slot: world.players[seat].slot,
    teamSize: ctx.teamSize,
    tickRate: ctx.rules.tickRate,
    windowTicks: ctx.windowTicks,
    map,
    balance: ctx.balance,
    mode,
  });
  const bots = world.players.map((p) => createBot(types[p.seat % types.length], { ...init(p.seat), seed: 7, lane: lanes[p.seat % ctx.teamSize] }));
  return {
    views: (seat) => buildPlayerView(ctx, world, seat),
    init,
    over: () => world.winner !== -1,
    advance() {
      for (let seat = 0; seat < ctx.seats; seat++) for (const cmd of bots[seat].onWindow(buildPlayerView(ctx, world, seat))) submitCommand(ctx, world, seat, cmd);
      for (let i = 0; i < ctx.windowTicks; i++) step(ctx, world);
    },
  };
}

const BUILDS = ["poke", "burst", "onhit", "tank", "assassin", "zone", "dodger", "augments"];

test("round trip: a script reads exactly the view the rules core built", async () => {
  const m = match("backstreet", "2v2", ["zone", "burst", "poke", "tank"]);
  const log: string[] = [];
  const host = await createScriptHost({
    package: { manifest: { name: "dumper", api: 1, automation: "full" }, files: { "main.lua": DUMPER } },
    init: m.init(1),
    limits: { instructionsPerWindow: 100_000_000 },
    onLog: (line) => log.push(line),
  });
  let compared = 0;
  let withZones = 0;
  let withCasting = 0;
  let withEffects = 0;
  for (let w = 0; w < 2400 && !m.over(); w++) {
    // Every eighth window, and every window in which something of the Program system is on screen.
    const view = m.views(1);
    const rich = view.zones.length > 0 || view.entities.some((e) => e.casting !== null || e.effects.length > 0 || e.subtype === "program");
    if (w % 8 === 0 || rich) {
      log.length = 0;
      const result = host.onWindow(view);
      assert.equal(host.haltReason, null, host.haltReason?.detail);
      assert.ok(result.log.length < 200, "the dump fits into the log of a window");
      assert.equal(log.join(""), dump(view), `window ${w}`);
      compared++;
      if (view.zones.length > 0) withZones++;
      if (view.entities.some((e) => e.casting !== null)) withCasting++;
      if (view.entities.some((e) => e.effects.length > 0)) withEffects++;
    }
    m.advance();
  }
  assert.ok(compared > 300, `${compared} windows compared`);
  assert.ok(withZones > 0 && withCasting > 0 && withEffects > 0, `zones ${withZones}, wind-ups ${withCasting}, statuses ${withEffects}`);
});

test("coverage: the schema knows every field and every event of real views", () => {
  const unknown = new Set<string>();
  const eventTypes = new Set<string>();
  for (const [mapId, modeId, windows] of [["district", "4v4", 3000], ["backstreet", "1v1", 3000]] as const) {
    const m = match(mapId, modeId, BUILDS);
    for (let w = 0; w < windows && !m.over(); w++) {
      for (const seat of [0, mapId === "district" ? 5 : 1]) {
        const view = m.views(seat);
        if (w % 5 === 0) for (const u of unknownFields(view)) unknown.add(u);
        for (const ev of view.events) eventTypes.add(ev.type);
      }
      m.advance();
    }
  }
  assert.deepEqual([...unknown], [], "fields the rules core sends and src/schema.ts does not describe");
  // The matches produce most event types; each of them has a struct.
  const known = new Set(EVENTS.map((e) => e.name));
  for (const t of eventTypes) assert.ok(known.has(t), `event type ${t}`);
  assert.ok(eventTypes.size >= 12, [...eventTypes].sort().join(","));
});

test("coverage: an event type the host does not know still reaches the script, as a plain table", async () => {
  const m = match("backstreet", "1v1", ["augments"]);
  const log: string[] = [];
  const host = await createScriptHost({
    package: {
      manifest: { name: "t", api: 1, automation: "full" },
      files: { "main.lua": `function on_event(ev) if ev.type == "weather" then print(ev.type, ev.tick, ev.kind, ev.strength, ev.where.x, #ev.list) end end` },
    },
    init: m.init(0),
    onLog: (line) => log.push(line),
  });
  const view = m.views(0);
  const future = { type: "weather", tick: 12, kind: "rain", strength: 0.5, where: { x: 3, y: 4 }, list: [1, 2, 3] };
  host.onWindow({ ...view, events: [...view.events, future as never] });
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  assert.deepEqual(log, ["weather\t12\train\t0.5\t3\t3"]);
});

test("schema: every field has a description and a known kind", () => {
  const names = new Set<string>();
  for (const s of STRUCTS) {
    assert.ok(s.doc.length > 10, s.name);
    assert.ok(!names.has(s.name), `struct ${s.name} is listed once`);
    names.add(s.name);
    for (const f of s.fields) {
      assert.ok(f.doc.length > 3, `${s.name}.${f.name} has a description`);
      if (["struct", "ostruct", "list", "olist"].includes(f.kind)) assert.ok(f.of, `${s.name}.${f.name} names its shape`);
    }
  }
});

test("generated: src/stdlib.generated.ts matches the Lua sources", () => {
  const current = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "..", "src", "stdlib.generated.ts"), "utf8");
  assert.equal(current, generate(), "run: node packages/script-host/scripts/embed-lua.ts");
});
