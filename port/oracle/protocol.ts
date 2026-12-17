// Bytes for the protocol: what the TypeScript codec writes and how it judges what it reads, as files the C++ codec
// (native/protocol) must reproduce and decode.
//
//   node port/oracle/protocol.ts            writes port/oracle/fixtures/protocol/
//   node port/oracle/protocol.ts --check    writes nothing; exit 1 if the files on disk are not what it would write
//
// Three files, one JSON object per line:
//   server.jsonl   {"kind", "text"}: a server message of every kind as encodeMessage wrote it. C++: decode `text`,
//                  encode the result, get the same bytes.
//   client.jsonl   {"kind", "text", "verdict"}: frames a client could send, good and bad, with what
//                  parseClientMessage says: {"ok":true,"value":...,"encoded":"..."} or {"ok":false,"code","detail"}.
//                  C++: the same verdict; for a good frame, encoding the value gives `encoded`.
//   views.jsonl.xz {"w","view","key","frame","decoded"}: the views of one seat of a real match in order, each with
//                  the frame the ViewEncoder made of it (full snapshot or delta) and the value hash of what the
//                  ViewDecoder made of the frames so far. C++: the encoder fed `view` after `view` gives `frame`
//                  byte for byte; the decoder fed `frame` after `frame` gives a view whose hash is `decoded`.
//
// The lists below are checked against the unions in packages/protocol/src/messages.ts: a message type or an error
// code that has no line here stops the generator, so a kind added to the protocol cannot be forgotten.
import { execFileSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { register } from "node:module";
import { join } from "node:path";
import { REPO } from "./lib/core.ts";
import { valueHash } from "./lib/hash.ts";

register("./lib/hooks.mjs", import.meta.url);

const protocol = await import("@cyberlane/protocol");
type ServerMessage = import("@cyberlane/protocol").ServerMessage;
type ErrorCode = import("@cyberlane/protocol").ErrorCode;
const { createReference } = await import("./lib/core.ts");
const { createPlayers } = await import("./lib/players.ts");

const dir = join(REPO, "port", "oracle", "fixtures", "protocol");
const HASH = "3f".repeat(32);
const TOKEN = "k7Qm2xLw9ZpRt4VnB8sYc1Hd";

// ---- one match, for real content in "start" and for the view stream --------------------------------------------

const setup = { core: "sim" as const, map: "backstreet", mode: "2v2", seed: 31 };
const ref = (await createReference(setup)) as Awaited<ReturnType<typeof createReference>> & {
  ctx: { teamSize: number; balance: unknown };
  world: { players: { team: number; slot: number }[] };
  content: { map: unknown; mode: { automation?: string }; pricing: unknown };
};
const specs = [
  { type: "poke", lane: "mid" },
  { type: "burst", lane: "mid" },
  { type: "zone", lane: "mid" },
  { type: "tank", lane: "mid" },
];
const players = await createPlayers(specs, {
  seats: ref.seats,
  teamSize: ref.ctx.teamSize,
  tickRate: ref.tickRate,
  windowTicks: ref.windowTicks,
  seed: setup.seed,
  seat: (seat) => ({ team: ref.world.players[seat].team === 0 ? "A" : "B", slot: ref.world.players[seat].slot }),
  content: ref.content,
  balance: ref.ctx.balance,
});

// ---- server messages -------------------------------------------------------------------------------------------

const ERROR_CODES: ErrorCode[] = [
  "badJson", "badMessage", "tooLarge", "binary", "version", "helloFirst", "unknownMode", "unknownMap", "unknownRoom", "roomFull", "serverFull", "notInRoom", "notHost", "notInLobby",
  "badSeat", "seatTaken", "noHumans", "notRunning", "notSeated", "badCommand", "rateLimited", "matchOver", "badTicket", "accountRequired", "inRoom", "inQueue", "notQueued", "queueRoom",
  "unknownParty", "partyFull", "notLeader", "partyTooLarge", "partyNotReady", "scriptLevel", "internal",
];

const seats = [
  { seat: 0, team: "A" as const, slot: 0, human: { name: "Ada", connected: true, account: true, tier: "Gold", script: { name: "assist-orbwalk", level: "noMovement" as const, hash: HASH } }, bot: "laner", lane: "mid", figure: "lux" as const },
  { seat: 1, team: "A" as const, slot: 1, human: null, bot: "denier", lane: "mid", figure: "hush" as const },
  { seat: 2, team: "B" as const, slot: 0, human: { name: "Björn Ünal", connected: false }, bot: "laner", lane: "mid", figure: "magpie" as const },
  { seat: 3, team: "B" as const, slot: 1, human: null, bot: "denier", lane: "mid", figure: "halo" as const },
];

const server: ServerMessage[] = [
  { t: "welcome", v: protocol.PROTOCOL_VERSION, token: TOKEN, name: "Ada", modes: [{ id: "4v4", maps: ["district"], teamSize: 4, windowTicks: 3, automation: "scripted" }, { id: "1v1", maps: ["backstreet"], teamSize: 1, windowTicks: 3, automation: "scripted" }] },
  { t: "welcome", v: protocol.PROTOCOL_VERSION, token: TOKEN, name: "Ada", modes: [], account: true },
  { t: "room", room: { code: "QWXZ", mode: "2v2", map: "backstreet", state: "lobby", hostName: "Ada", isHost: true, you: 0, seats, watching: ["Cem", "Dörte \"D\" Müller"], lastWinner: null, bots: "default", automation: "full" } },
  { t: "room", room: { code: "HJKL", mode: "2v2", map: "backstreet", state: "running", hostName: "", isHost: false, you: null, seats, watching: [], lastWinner: "draw", bots: "programs", kind: "queue", ranked: true, automation: "human" } },
  { t: "party", party: { code: "ABCDEF", members: [{ name: "Ada", leader: true }, { name: "Cem", leader: false }], isLeader: true } },
  { t: "party", party: null },
  { t: "queue", queue: { mode: "4v4", waited: 12.5, waiting: 3, botsAfter: 45 } },
  { t: "queue", queue: null },
  { t: "result", result: { mode: "4v4", ranked: true, outcome: "win", left: false, tierBefore: "Silver", tierAfter: "Gold" } },
  { t: "result", result: { mode: "1v1", ranked: false, outcome: "aborted", left: true, tierBefore: null, tierAfter: null } },
  { t: "lobby" },
  {
    t: "start",
    match: {
      modeId: "2v2",
      mapId: "backstreet",
      seat: 2,
      team: "B",
      tickRate: ref.tickRate,
      windowTicks: ref.windowTicks,
      map: ref.content.map as never,
      balance: ref.ctx.balance as never,
      mode: ref.content.mode as never,
      roster: [
        { seat: 0, team: "A", name: "Ada", bot: null, figure: "lux", script: { name: "assist-orbwalk", level: "noMovement", hash: HASH } },
        { seat: 1, team: "A", name: "Denier", bot: "denier", figure: "hush" },
        { seat: 2, team: "B", name: "Björn Ünal", bot: null, figure: "magpie" },
        { seat: 3, team: "B", name: "Denier", bot: "denier", figure: "halo" },
      ],
      pricing: ref.content.pricing as never,
      automation: "full",
    },
  },
  { t: "loading", loading: { phase: "loading", ms: 20000, progress: [0, 0.25, 1, 1], ready: [false, false, true, true] } },
  { t: "loading", loading: { phase: "countdown", ms: 2999.5, progress: [1, 1, 1, 1], ready: [true, true, true, true] } },
  { t: "loading", loading: { phase: "running", ms: 0, progress: [1, 0.5], ready: [true, false] } },
  { t: "ack", n: 0, w: 0, q: 0 },
  { t: "ack", n: 4711, w: 1570, q: 2147483647 },
  ...ERROR_CODES.map((code, i): ServerMessage => (i % 3 === 0 ? { t: "error", code } : i % 3 === 1 ? { t: "error", code, n: i } : { t: "error", code, n: i * 7, detail: `detail of ${code}: "quoted" \\ and ünicode` })),
  { t: "pong", c: 1, tick: 0 },
  { t: "pong", c: 1699999999.125, tick: 54000 },
];

// ---- client frames ---------------------------------------------------------------------------------------------

const needle = { id: "needle", name: "Needle", root: { block: "act.active", castTime: 0.15, charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 16 }] }, do: [{ block: "del.line", range: 8, width: 0.6, speed: 24, onHit: [{ block: "dmg.direct", amount: { flat: 20, compute: 0.4 }, type: "tech" }] }] } };
const cmd = (n: number, c: unknown): string => JSON.stringify({ t: "cmd", n, cmd: c });
const bigBuild = { augments: { weapon: 3 }, programs: Array.from({ length: 12 }, (_, i) => ({ ...needle, id: "needle" + i })) };
const clientFrames: { kind: string; text: string }[] = [
  // Every type, well formed.
  { kind: "hello", text: JSON.stringify({ t: "hello", v: protocol.PROTOCOL_VERSION, name: "Ada" }) },
  { kind: "hello", text: JSON.stringify({ t: "hello", v: protocol.PROTOCOL_VERSION, name: "  Björn​ Ünal  ", token: TOKEN }) },
  { kind: "hello", text: JSON.stringify({ t: "hello", v: 1, name: "", ticket: TOKEN }) },
  { kind: "queue", text: '{"t":"queue","mode":"4v4"}' },
  { kind: "unqueue", text: '{"t":"unqueue"}' },
  { kind: "party", text: '{"t":"party","op":"create"}' },
  { kind: "party", text: '{"t":"party","op":"leave"}' },
  { kind: "party", text: '{"t":"party","op":"join","code":"abcdef"}' },
  { kind: "create", text: '{"t":"create","mode":"4v4","map":"district"}' },
  { kind: "create", text: '{"t":"create","mode":"2v2","map":"backstreet","bots":"programs","automation":"noMovement"}' },
  { kind: "join", text: '{"t":"join","code":"qwxz"}' },
  { kind: "config", text: '{"t":"config","mode":"1v1","map":"backstreet","automation":"human"}' },
  { kind: "seat", text: '{"t":"seat","seat":3}' },
  { kind: "seat", text: '{"t":"seat","seat":null}' },
  { kind: "figure", text: '{"t":"figure","figure":"sudo"}' },
  { kind: "script", text: JSON.stringify({ t: "script", script: { name: "bot-needle", level: "full", hash: HASH } }) },
  { kind: "script", text: '{"t":"script","script":null}' },
  { kind: "start", text: '{"t":"start"}' },
  { kind: "leave", text: '{"t":"leave"}' },
  { kind: "loading", text: '{"t":"loading","progress":0}' },
  { kind: "loading", text: '{"t":"loading","progress":0.375}' },
  { kind: "loading", text: '{"t":"loading","progress":1}' },
  { kind: "ready", text: '{"t":"ready"}' },
  { kind: "ping", text: '{"t":"ping","c":1699999999.125}' },
  { kind: "cmd", text: cmd(0, { type: "move", x: 12.5, y: 40 }) },
  { kind: "cmd", text: cmd(1, { type: "stop" }) },
  { kind: "cmd", text: cmd(2, { type: "attack", target: 17 }) },
  { kind: "cmd", text: cmd(3, { type: "attack", target: 17, allowOwn: true, keep: true }) },
  { kind: "cmd", text: cmd(4, { type: "attackMove", x: 100, y: 75, target: 9 }) },
  { kind: "cmd", text: cmd(5, { type: "cast", program: "needle", x: 30.25, y: 20 }) },
  { kind: "cmd", text: cmd(6, { type: "cast", program: "lock", target: 12 }) },
  { kind: "cmd", text: cmd(7, { type: "cancel" }) },
  { kind: "cmd", text: cmd(8, { type: "quote", build: { augments: { weapon: 2, integrity: 1 } } }) },
  { kind: "cmd", text: cmd(9, { type: "commit", build: { augments: { weapon: 2 }, programs: [needle] }, quote: { revision: 3, cost: 250, refund: 0 } }) },
  { kind: "cmd", text: cmd(10, { type: "commit", build: bigBuild }) },
  // Spaces and another order of keys: the value is the same, its encoding is the codec's own.
  { kind: "cmd", text: '{ "cmd" : { "y" : 2 , "x" : 1 , "type" : "move" } , "n" : 11 , "t" : "cmd" }' },
  // What must be refused.
  { kind: "bad", text: "" },
  { kind: "bad", text: "{" },
  { kind: "bad", text: "null" },
  { kind: "bad", text: "[1,2]" },
  { kind: "bad", text: '"hello"' },
  { kind: "bad", text: '{"t":"dance"}' },
  { kind: "bad", text: '{"t":"toString"}' },
  { kind: "bad", text: '{"t":7}' },
  { kind: "bad", text: '{"t":"leave","extra":1}' },
  { kind: "bad", text: '{"t":"loading","progress":1.5}' },
  { kind: "bad", text: '{"t":"loading","progress":-0.1}' },
  { kind: "bad", text: '{"t":"loading","progress":"half"}' },
  { kind: "bad", text: '{"t":"loading"}' },
  { kind: "bad", text: '{"t":"ready","progress":1}' },
  { kind: "bad", text: '{"t":"hello","v":"8","name":"Ada"}' },
  { kind: "bad", text: '{"t":"hello","v":8}' },
  { kind: "bad", text: JSON.stringify({ t: "hello", v: 8, name: "x".repeat(300) }) },
  { kind: "bad", text: '{"t":"hello","v":8,"name":"Ada","token":"no spaces allowed"}' },
  { kind: "bad", text: '{"t":"queue","mode":"../etc"}' },
  { kind: "bad", text: '{"t":"party","op":"join","code":"ABC"}' },
  { kind: "bad", text: '{"t":"party","op":"join","code":"ABCDE1"}' },
  { kind: "bad", text: '{"t":"party","op":"create","code":"ABCDEF"}' },
  { kind: "bad", text: '{"t":"party","op":"merge"}' },
  { kind: "bad", text: '{"t":"create","mode":"4v4"}' },
  { kind: "bad", text: '{"t":"create","mode":"4v4","map":"district","bots":"fierce"}' },
  { kind: "bad", text: '{"t":"config","mode":"4v4","map":"district","automation":"total"}' },
  { kind: "bad", text: '{"t":"join","code":"QWIZ"}' },
  { kind: "bad", text: '{"t":"seat","seat":64}' },
  { kind: "bad", text: '{"t":"seat","seat":1.5}' },
  { kind: "bad", text: '{"t":"seat"}' },
  { kind: "bad", text: '{"t":"figure","figure":"Lux"}' },
  { kind: "bad", text: '{"t":"figure","figure":"constructor"}' },
  { kind: "bad", text: JSON.stringify({ t: "script", script: { name: "bot-needle", level: "human", hash: HASH } }) },
  { kind: "bad", text: JSON.stringify({ t: "script", script: { name: "Bot Needle", level: "full", hash: HASH } }) },
  { kind: "bad", text: JSON.stringify({ t: "script", script: { name: "bot-needle", level: "full", hash: "abc" } }) },
  { kind: "bad", text: JSON.stringify({ t: "script", script: { name: "bot-needle", level: "full", hash: HASH, more: 1 } }) },
  { kind: "bad", text: '{"t":"ping","c":"now"}' },
  { kind: "bad", text: '{"t":"ping","c":1e999}' },
  { kind: "bad", text: '{"t":"cmd","n":-1,"cmd":{"type":"stop"}}' },
  { kind: "bad", text: '{"t":"cmd","n":0}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"fly"}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"move","x":1}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"move","x":1,"y":2,"z":3}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"move","x":1e9,"y":2}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"attack","target":1.5}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"attack","target":3,"allowOwn":"yes"}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"cast","program":"needle","x":1}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"cast","program":"a program id that is far too long to be one"}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"quote"}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"commit","build":{"augments":{"weapon":-1}}}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"commit","build":{"augments":{"weapon":1.5}}}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"commit","build":{"augments":[]}}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"commit","build":{"augments":{},"programs":{}}}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"commit","build":{"augments":{}},"quote":{"revision":1}}}' },
  { kind: "bad", text: '{"t":"cmd","n":0,"cmd":{"type":"commit","build":{"augments":{},"__proto__":{"x":1}}}}' },
  { kind: "bad", text: JSON.stringify({ t: "hello", v: 8, name: "y".repeat(5000) }) },
  { kind: "bad", text: cmd(0, { type: "move", x: 1, y: 2, pad: "z".repeat(5000) }) },
  { kind: "bad", text: cmd(0, { type: "commit", build: { augments: {}, programs: Array.from({ length: 200 }, (_, i) => ({ ...needle, id: "n" + i })) } }) },
];

// ---- completeness against the declared unions ------------------------------------------------------------------

const source = readFileSync(join(REPO, "packages", "protocol", "src", "messages.ts"), "utf8");
const union = (name: string): string => {
  const at = source.indexOf(`export type ${name} =`);
  if (at < 0) throw new Error(`messages.ts has no type ${name}`);
  return source.slice(at, source.indexOf("\nexport type", at + 10) < 0 ? source.length : source.indexOf("\nexport type", at + 10));
};
const typesIn = (text: string): string[] => [...new Set([...text.matchAll(/\{ t: "([A-Za-z]+)"/g)].map((m) => m[1]))];
const need = (what: string, declared: string[], have: Set<string>): void => {
  const missing = declared.filter((d) => !have.has(d));
  if (missing.length > 0) throw new Error(`${what} without a fixture: ${missing.join(", ")}. Add lines to port/oracle/protocol.ts.`);
};
need("server message types", typesIn(union("ServerMessage")).concat(["view"]), new Set(server.map((m) => m.t).concat(["view"])));
need("client message types", typesIn(union("ClientMessage")), new Set(clientFrames.map((f) => f.kind)));
need("error codes", [...union("ErrorCode").matchAll(/\| "([A-Za-z]+)"/g)].map((m) => m[1]), new Set(ERROR_CODES));

// ---- the files -------------------------------------------------------------------------------------------------

const serverLines = server.map((m) => JSON.stringify({ kind: m.t, text: protocol.encodeMessage(m) }));
const clientLines = clientFrames.map((f) => {
  const checked = protocol.parseClientMessage(f.text);
  if ((f.kind === "bad") === checked.ok) throw new Error(`the frame ${f.text.slice(0, 80)} was expected to be ${f.kind === "bad" ? "refused" : "accepted"}`);
  const verdict = checked.ok ? { ok: true, value: checked.value, encoded: protocol.encodeMessage(checked.value) } : { ok: false, code: checked.code, detail: checked.detail };
  return JSON.stringify({ kind: f.kind, text: f.text, verdict });
});

// The view stream: seat 2 of the match above for 500 windows, through the encoder and back through the decoder.
const WINDOWS = 500;
const SEAT = 2;
const encoder = new protocol.ViewEncoder();
const decoder = new protocol.ViewDecoder();
const viewLines: string[] = [JSON.stringify({ stream: "views", setup, players: specs, seat: SEAT, windows: WINDOWS })];
let keys = 0;
for (let w = 0; w < WINDOWS && ref.winner() === null; w++) {
  for (let seat = 0; seat < ref.seats; seat++) {
    const view = ref.view(seat);
    if (seat === SEAT) {
      const raw = JSON.parse(JSON.stringify(view)) as unknown;
      const wire = protocol.wireView(view as never);
      // A reconnect in the middle: the encoder starts again with a full snapshot.
      if (w === 250) encoder.reset();
      const msg = encoder.message(wire.snapshot, wire.events);
      const frame = protocol.encodeMessage(msg);
      const decoded = decoder.apply(protocol.decodeServerMessage(frame) as never);
      if (msg.key) keys++;
      viewLines.push(JSON.stringify({ w, view: raw, key: msg.key, frame, decoded: valueHash(decoded) }));
    }
    for (const c of players[seat].onWindow(view)) ref.submit(seat, JSON.parse(JSON.stringify(c)));
  }
  for (let i = 0; i < ref.windowTicks && ref.winner() === null; i++) ref.step();
}

const files: Record<string, string> = {
  "server.jsonl": serverLines.join("\n") + "\n",
  "client.jsonl": clientLines.join("\n") + "\n",
  "views.jsonl": viewLines.join("\n") + "\n",
};
const summary = `${serverLines.length} server messages of ${new Set(server.map((m) => m.t)).size} kinds, ${clientLines.length} client frames (${clientFrames.filter((f) => f.kind === "bad").length} to refuse), ${viewLines.length - 1} views of one seat (${keys} full snapshots, the rest deltas)`;

if (process.argv.includes("--check")) {
  let bad = 0;
  for (const name of Object.keys(files)) {
    const path = join(dir, name === "views.jsonl" ? name + ".xz" : name);
    const have = !existsSync(path) ? null : name === "views.jsonl" ? execFileSync("xz", ["-dc", path], { maxBuffer: 1 << 30 }).toString("utf8") : readFileSync(path, "utf8");
    if (have !== files[name]) {
      process.stdout.write(`${path}: ${have === null ? "missing" : "not what the codec writes now"}\n`);
      bad++;
    }
  }
  process.stdout.write(bad === 0 ? `protocol fixtures are current: ${summary}\n` : "write them again: node port/oracle/protocol.ts\n");
  process.exitCode = bad === 0 ? 0 : 1;
} else {
  mkdirSync(dir, { recursive: true });
  writeFileSync(join(dir, "server.jsonl"), files["server.jsonl"]);
  writeFileSync(join(dir, "client.jsonl"), files["client.jsonl"]);
  writeFileSync(join(dir, "views.jsonl.xz"), execFileSync("xz", ["-9", "-c"], { input: files["views.jsonl"], maxBuffer: 1 << 30 }));
  process.stdout.write(`${dir}: ${summary}\n`);
}
