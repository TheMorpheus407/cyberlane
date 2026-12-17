// The milestone over sockets: the program cyberlane_server (native/server) and the TypeScript server
// (packages/server) each run the same match for a TypeScript guest: a room of the mode on the map, the guest on a
// seat (it loads, says ready and then does nothing), the mode's bots on the others, the same seed. Both go through
// the loading screen and the common start of protocol 9 to the end of the match, and their command logs (state hash
// and commands of every window, the end record) must be the same file.
//
//   node native/tests/server/milestone/wire.mjs <cyberlane_server> [mode] [map] [seed] [speed]
// Run from the repository root with its node_modules. Exit code 0 when the logs are equal.
import { spawn } from "node:child_process";
import { mkdtempSync, readdirSync, readFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { WebSocket } from "ws";
import { startServer } from "../../../../packages/server/src/index.ts";
import { PROTOCOL_VERSION } from "../../../../packages/protocol/src/index.ts";

const [binary, mode = "4v4", map = "district", seedText = "7", speedText = "30"] = process.argv.slice(2);
if (!binary) {
  console.error("usage: node wire.mjs <cyberlane_server> [mode] [map] [seed] [speed]");
  process.exit(2);
}
const seed = Number(seedText), speed = Number(speedText);

/** Plays the guest against a server; resolves with what it saw when the match is over. */
function guest(url, label) {
  return new Promise((resolve, reject) => {
    const seen = { frames: [], welcome: 0, start: 0, loading: [], views: 0, keys: 0, bytes: 0, lastTick: 0, winner: null, errors: [] };
    const ws = new WebSocket(url, { perMessageDeflate: false });
    const send = (m) => ws.send(JSON.stringify(m));
    const timer = setTimeout(() => reject(new Error(`${label}: the match did not end in time (tick ${seen.lastTick})`)), 45 * 60 * 1000);
    ws.on("open", () => send({ t: "hello", v: PROTOCOL_VERSION, name: "Milestone" }));
    ws.on("error", (err) => reject(new Error(`${label}: ${err.message}`)));
    ws.on("message", (data) => {
      const text = String(data);
      seen.bytes += text.length;
      seen.frames.push(text);
      const m = JSON.parse(text);
      if (m.t === "welcome") { seen.welcome++; send({ t: "create", mode, map }); }
      else if (m.t === "room") {
        if (m.room.state === "lobby" && seen.start === 0 && !seen.asked) { seen.asked = true; send({ t: "start" }); }
        if (m.room.state === "lobby" && seen.start > 0) {
          seen.winner = m.room.lastWinner;
          clearTimeout(timer);
          ws.close();
          resolve(seen);
        }
      } else if (m.t === "start") { seen.start++; seen.seat = m.match.seat; seen.roster = m.match.roster.map((r) => r.bot ?? "human"); send({ t: "loading", progress: 0.5 }); send({ t: "ready" }); }
      else if (m.t === "loading") { if (seen.loading[seen.loading.length - 1] !== m.loading.phase) seen.loading.push(m.loading.phase); }
      else if (m.t === "view") { seen.views++; if (m.key) seen.keys++; seen.lastTick = m.s.tick; }
      else if (m.t === "error") { seen.errors.push(m.code); if (m.code === "internal" || seen.start === 0) reject(new Error(`${label}: the server answered ${text}`)); }
    });
  });
}

function logOf(dir) {
  const files = readdirSync(dir).filter((f) => f.endsWith(".log.jsonl"));
  if (files.length !== 1) throw new Error(`${dir} has ${files.length} logs`);
  return readFileSync(join(dir, files[0]), "utf8");
}

// ---- the TypeScript server ----
const tsDir = mkdtempSync(join(tmpdir(), "cl-wire-ts-"));
const ts = await startServer({ port: 0, seed, speed, logDir: tsDir, log: () => {} });
// ---- cyberlane_server ----
const cppDir = mkdtempSync(join(tmpdir(), "cl-wire-cpp-"));
const port = 20000 + Math.floor(Math.random() * 20000);
const child = spawn(binary, ["--port", String(port), "--host", "127.0.0.1", "--log-dir", cppDir, "--seed", String(seed), "--speed", String(speed)], { stdio: ["ignore", "pipe", "inherit"] });
await new Promise((resolve, reject) => {
  let out = "";
  child.stdout.on("data", (d) => { out += d; if (out.includes("ws://")) resolve(); });
  child.on("exit", (code) => reject(new Error(`cyberlane_server ended with ${code}: ${out}`)));
});

const started = Date.now();
const [a, b] = await Promise.all([guest(ts.wsUrl, "TypeScript"), guest(`ws://127.0.0.1:${port}/ws`, "cyberlane_server")]);
console.log(`both matches over after ${Math.round((Date.now() - started) / 1000)} s (${mode} on ${map}, seed ${seed}, speed ${speed})`);
await new Promise((r) => setTimeout(r, 500));
await ts.close();
const ended = new Promise((resolve) => child.on("exit", (code, signal) => resolve(code ?? signal)));
child.kill("SIGTERM");
const exit = await ended;

let failures = 0;
const same = (what, x, y) => {
  const ok = JSON.stringify(x) === JSON.stringify(y);
  if (!ok) failures++;
  console.log(`  ${ok ? "same" : "DIFFERENT"}  ${what}: ${ok ? JSON.stringify(x) : `TypeScript ${JSON.stringify(x)}, cyberlane_server ${JSON.stringify(y)}`}`);
};
same("the roster", a.roster, b.roster);
same("the phases of the start (protocol 9)", a.loading, b.loading);
same("the winner the room names", a.winner, b.winner);
same("the tick of the last view", a.lastTick, b.lastTick);
same("views received", a.views, b.views);
same("errors", a.errors, b.errors);
const tsLog = logOf(tsDir), cppLog = logOf(cppDir);
const tsLines = tsLog.split("\n"), cppLines = cppLog.split("\n");
let first = -1;
for (let i = 0; i < Math.max(tsLines.length, cppLines.length); i++) if (tsLines[i] !== cppLines[i]) { first = i; break; }
if (first >= 0) {
  failures++;
  console.log(`  DIFFERENT  the command logs, first at line ${first + 1}:\n      TypeScript:       ${String(tsLines[first]).slice(0, 300)}\n      cyberlane_server: ${String(cppLines[first]).slice(0, 300)}`);
} else {
  console.log(`  same  the command logs: ${tsLines.length - 1} lines (${tsLog.length} bytes), end ${tsLines[tsLines.length - 2]}`);
}
// Frame for frame what the guest was sent, except what a server makes up itself (token, room code): the same value
// in every frame (members compared by key), and how many frames are the same bytes. A record of the rules core is
// written in the order of its declared fields here and in the order of its JSON file there, so the order of members
// may differ where content is passed on (the match's start).
const neutral = (t) => t.replace(/"token":"[^"]*"/, '"token":"-"').replace(/"code":"[A-Z]{4}"/, '"code":"-"');
const canonical = (v) => Array.isArray(v) ? v.map(canonical) : v && typeof v === "object" ? Object.fromEntries(Object.keys(v).sort().map((k) => [k, canonical(v[k])])) : v;
let bytesSame = 0, valueDiffers = -1;
const kinds = {};
for (let i = 0; i < Math.max(a.frames.length, b.frames.length); i++) {
  const x = neutral(a.frames[i] ?? "null"), y = neutral(b.frames[i] ?? "null");
  if (x === y) { bytesSame++; continue; }
  const cx = JSON.stringify(canonical(JSON.parse(x))), cy = JSON.stringify(canonical(JSON.parse(y)));
  if (cx !== cy && valueDiffers < 0) {
    valueDiffers = i;
    let at = 0;
    while (at < cx.length && cx[at] === cy[at]) at++;
    console.log(`  DIFFERENT  the frames sent to the guest, by value: first frame ${i} of ${a.frames.length}/${b.frames.length}:\n      TypeScript:       ...${cx.slice(Math.max(0, at - 100), at + 200)}\n      cyberlane_server: ...${cy.slice(Math.max(0, at - 100), at + 200)}`);
  }
  const t = JSON.parse(x)?.t ?? "?";
  kinds[t] = (kinds[t] ?? 0) + 1;
}
if (valueDiffers >= 0) failures++;
else console.log(`  same  every frame sent to the guest, by value: ${a.frames.length} frames; ${bytesSame} of them the same bytes` + (bytesSame < a.frames.length ? `, in the others only the order of members differs (${JSON.stringify(kinds)})` : ""));
same("cyberlane_server ended on SIGTERM with", 0, exit);
console.log(failures === 0 ? "wire: the same match on both servers" : `wire: ${failures} DIFFERENT`);
process.exit(failures === 0 ? 0 : 1);
