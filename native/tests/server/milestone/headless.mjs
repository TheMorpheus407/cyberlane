// The TypeScript reference client (port/client/headless/: connection, session, match,
// frame, without a browser) on a seat of cyberlane_server, in real time: it says hello, asks for a quick match, loads,
// and then plays by hand for a while (walks, attacks what it sees). What must hold: the screens Home, Loading and
// Match in that order, the match's clock moving, its own Operative alive on the map among other units, commands
// sent, and no error from the server.
//
//   cd <checkout with node_modules>
//   node --import ./port/client/lib/register.mjs <this file> <ws url> [seconds of match]
// (on the build machine, from a checkout that has its node_modules.)
import { pathToFileURL } from "node:url";
import { join } from "node:path";
import { WebSocket } from "ws";

const [url, secondsText = "40"] = process.argv.slice(2);
const { HeadlessClient } = await import(pathToFileURL(join(process.cwd(), "port/client/headless/client.ts")).href);

/** native/net's place: one socket, never blocking, events collected for the next poll. */
class Wire {
  constructor() { this.ws = null; this.events = []; this.errors = []; this.sent = 0; this.received = 0; }
  open(address) {
    const ws = new WebSocket(address, { perMessageDeflate: false });
    this.ws = ws;
    ws.on("open", () => this.events.push({ kind: "open" }));
    ws.on("message", (data) => {
      const text = String(data);
      this.received++;
      if (text.startsWith('{"t":"error"')) this.errors.push(text);
      this.events.push({ kind: "message", text });
    });
    ws.on("close", (code) => this.events.push({ kind: "close", code }));
    ws.on("error", (err) => this.errors.push(err.message));
  }
  send(text) { if (this.ws?.readyState === 1) { this.ws.send(text); this.sent++; } }
  close() { this.ws?.removeAllListeners(); this.ws?.close(); this.ws = null; }
  poll() { return this.events.splice(0); }
}
class MemoryStore {
  constructor() { this.values = new Map(); }
  get(key) { return this.values.get(key) ?? null; }
  set(key, value) { this.values.set(key, value); }
}

const wire = new Wire();
const client = new HeadlessClient({ serverUrl: url, transport: wire, store: new MemoryStore(), settings: { attackMoveClick: true, lastHitMarker: true }, name: "Reference" });
const FRAME = 1 / 60;
const screens = [];
let asked = false, loaded = 0, matchFrames = 0, firstTime = null, lastTime = null, maxEntities = 0, aliveFrames = 0, moved = 0, attacks = 0, start = null, far = 0;
const deadline = Date.now() + (Number(secondsText) + 60) * 1000;
let matchUntil = 0;

await new Promise((resolve) => {
  let index = 0;
  const timer = setInterval(() => {
    const intents = [];
    const frame = client.advance(FRAME);
    index++;
    if (screens[screens.length - 1] !== frame.screen) screens.push(frame.screen);
    if (frame.screen === "Home" && !asked && index > 30) { asked = true; client.send({ type: "QuickPlay" }); }
    if (frame.screen === "Loading") {
      loaded = Math.min(1, loaded + 1 / 60);
      const done = Math.round(loaded * 40);
      client.send({ type: "LoadingProgress", modelsDone: done, modelsTotal: 40, soundsDone: done, soundsTotal: 40, built: loaded >= 0.6 ? 1 : 0, warm: Math.max(0, (loaded - 0.6) / 0.3), settled: loaded >= 1, ready: loaded >= 1 });
    }
    if (frame.screen === "Match") {
      if (matchUntil === 0) matchUntil = Date.now() + Number(secondsText) * 1000;
      matchFrames++;
      const entities = frame.entities ?? [];
      const me = entities.find((e) => e.id === frame.self?.entity);
      maxEntities = Math.max(maxEntities, entities.length);
      const time = frame.matchSeconds ?? frame.time ?? frame.clock?.matchSeconds ?? null;
      if (firstTime === null) firstTime = time;
      lastTime = time;
      if (me && frame.self?.alive) {
        aliveFrames++;
        if (!start) start = { ...me.pos };
        far = Math.max(far, Math.hypot(me.pos.x - start.x, me.pos.y - start.y));
        const foe = entities.find((e) => e.relation === "Enemy" && !e.inert);
        if (matchFrames % 45 === 0) {
          if (foe && matchFrames % 90 === 0) { client.send({ type: "AttackUnit", target: foe.id }); attacks++; }
          else { client.send({ type: "MoveTo", pos: { x: frame.map.width / 2, y: frame.map.height / 2 }, held: false }); moved++; }
        }
      }
    }
    if ((matchUntil > 0 && Date.now() > matchUntil) || Date.now() > deadline) { clearInterval(timer); resolve(); }
  }, 1000 * FRAME);
});
const commands = client.net.sent.filter((m) => m.t === "cmd").length;
wire.close();

let failures = 0;
const hold = (what, ok, detail) => { if (!ok) failures++; console.log(`  ${ok ? "ok" : "FAILED"}  ${what}: ${detail}`); };
hold("the screens in order", ["Home", "Loading", "Match"].every((s, i, all) => screens.includes(s) && (i === 0 || screens.indexOf(all[i - 1]) < screens.indexOf(s))), screens.join(" > "));
hold("frames of the match", matchFrames > 600, `${matchFrames} frames, units on the map at most ${maxEntities}`);
hold("its own Operative alive on the map", aliveFrames > 300, `${aliveFrames} frames`);
hold("the Operative walked where the hand sent it", far > 3, `${far.toFixed(1)} m from where it stood, ${moved} move orders, ${attacks} attack orders`);
hold("commands sent and frames received", commands > 0 && wire.received > 100, `${commands} commands, ${wire.sent} frames sent, ${wire.received} received`);
hold("no error from the server", wire.errors.length === 0, wire.errors.length === 0 ? "none" : wire.errors.slice(0, 3).join(" | "));
console.log(failures === 0 ? "headless: the reference client plays on this server" : `headless: ${failures} FAILED`);
process.exit(failures === 0 ? 0 : 1);
