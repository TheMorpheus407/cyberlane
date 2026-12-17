// native/net against the TypeScript side, on a machine that has the repository with its node_modules and the proof
// programs built (README.md here). Two parts:
//
//   1. Servers: TypeScript clients of the `ws` package (the ones the TypeScript server's tests and tools use) run the
//      same cases against a reference server made of `ws` and node:http, configured as packages/server/src/server.ts
//      configures it, and against proof_server (native/net). The outcomes must be the same, case by case.
//   2. Clients: proof_client (native/net) plays a guest against the real TypeScript match server
//      (packages/server/src/main.ts): hello, room, start, views, ping, refused frames, leave, close.
//
// usage: node native/tests/net/proof/interop.mjs <build dir> [<ts server dir> <protocol version>]...
//   <build dir> holds proof_server and proof_client. Each further pair names a checkout whose match server proof_client
//   plays against, with the protocol version it speaks (default: this checkout, version from its messages.ts).
// Exit code 0 if every case agrees and every client run ends "ok".
import { spawn } from "node:child_process";
import { mkdtempSync, readFileSync, existsSync } from "node:fs";
import { createServer } from "node:http";
import { connect as tcpConnect } from "node:net";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { WebSocket, WebSocketServer } from "ws";

const MAX_FRAME = 56 * 1024;
const [buildDir, ...pairs] = process.argv.slice(2);
if (!buildDir) {
  console.error("usage: node interop.mjs <build dir> [<ts server dir> <protocol version>]...");
  process.exit(2);
}

// ---- the reference server: what proof_server does, with ws and node:http ------------------------------------------

function referenceServer() {
  const http = createServer((req, res) => {
    const path = (req.url ?? "/").split("?")[0];
    if (path === "/healthz") return res.writeHead(200, { "content-type": "text/plain" }).end("ok\n");
    res.writeHead(404, { "content-type": "text/plain" }).end("Cyberlane match server. WebSocket at /ws\n");
  });
  const wss = new WebSocketServer({ noServer: true, maxPayload: MAX_FRAME, perMessageDeflate: false });
  http.on("upgrade", (req, socket, head) => {
    const [path, query] = (req.url ?? "").split("?");
    if (path !== "/ws") return socket.destroy();
    if (query?.startsWith("refuse=")) {
      const code = Number(query.slice(7));
      return socket.end(`HTTP/1.1 ${code} ${code === 403 ? "Forbidden" : "Service Unavailable"}\r\nConnection: close\r\n\r\n`);
    }
    wss.handleUpgrade(req, socket, head, (ws) => {
      ws.on("message", (data, isBinary) => {
        const buf = Array.isArray(data) ? Buffer.concat(data) : Buffer.isBuffer(data) ? data : Buffer.from(data);
        if (isBinary) return ws.send(`binary ${buf.length}`);
        const text = buf.toString("utf8");
        if (text.startsWith("close:")) return ws.close(Number(text.slice(6)), "closed by request");
        if (text === "terminate") return ws.terminate();
        if (text === "ping") return ws.ping();
        ws.send(text);
      });
      ws.on("pong", () => ws.send("pong"));
      ws.on("error", () => {});
    });
  });
  return new Promise((resolveStart) => http.listen(0, "127.0.0.1", () => resolveStart({ port: http.address().port, close: () => { http.closeAllConnections(); http.close(); for (const c of wss.clients) c.terminate(); } })));
}

async function nativeServer() {
  const dir = mkdtempSync(join(tmpdir(), "cl-proof-"));
  const portFile = join(dir, "port");
  const child = spawn(join(buildDir, "proof_server"), [portFile], { stdio: ["ignore", "inherit", "inherit"] });
  for (let i = 0; i < 200 && !existsSync(portFile); i++) await sleep(25);
  for (let i = 0; i < 200 && readFileSync(portFile, "utf8").trim() === ""; i++) await sleep(25);
  const port = Number(readFileSync(portFile, "utf8").trim());
  return { port, close: () => child.kill("SIGTERM") };
}

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// ---- the cases: each returns what a client saw, as plain data ---------------------------------------------------------

/** Opens a client and records everything; resolves when it closed or after `ms`. */
function session(port, path, act, ms = 5000) {
  return new Promise((done) => {
    const seen = { opened: false, messages: [], errors: [], close: null, pongs: 0 };
    const ws = new WebSocket(`ws://127.0.0.1:${port}${path}`, { perMessageDeflate: false });
    const finish = () => done(seen);
    const timer = setTimeout(() => { ws.terminate(); seen.timedOut = true; }, ms);
    ws.on("open", () => { seen.opened = true; act(ws, seen); });
    ws.on("message", (data, isBinary) => seen.messages.push(isBinary ? `<binary ${data.length}>` : String(data)));
    ws.on("pong", () => seen.pongs++);
    ws.on("unexpected-response", (_req, res) => { seen.errors.push(`unexpected response ${res.statusCode}`); ws.terminate(); });
    ws.on("error", (err) => seen.errors.push(err.message.replace(/ECONNRESET|socket hang up/, "hang up")));
    ws.on("close", (code, reason) => { clearTimeout(timer); seen.close = { code, reason: String(reason) }; setTimeout(finish, 20); });
  });
}

function raw(port, text, ms = 1500) {
  return new Promise((done) => {
    const sock = tcpConnect(port, "127.0.0.1");
    let got = "";
    sock.on("connect", () => sock.write(text));
    sock.on("data", (d) => { got += d.toString("latin1"); });
    const end = () => done(got.split("\r\n")[0] + " | " + (got.match(/HTTP\/1\.1 \d+/g) ?? []).length + " answer(s), " + (got.split("ok\n").length - 1) + " body/bodies");
    sock.on("close", end);
    sock.on("error", () => {});
    setTimeout(() => sock.destroy(), ms);
  });
}

/** After a valid handshake, writes `frame` as it is and reports the close frame the server sent back. */
function rawFrame(port, frame) {
  return new Promise((done) => {
    const sock = tcpConnect(port, "127.0.0.1");
    let buf = Buffer.alloc(0);
    let upgraded = false;
    sock.on("connect", () => sock.write("GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n"));
    sock.on("data", (d) => {
      buf = Buffer.concat([buf, d]);
      if (!upgraded) {
        const end = buf.indexOf("\r\n\r\n");
        if (end < 0) return;
        upgraded = true;
        buf = buf.subarray(end + 4);
        sock.write(frame);
      }
    });
    const report = () => {
      if (buf.length >= 4 && (buf[0] & 0x0f) === 8) return done(`close frame ${buf.readUInt16BE(2)}`);
      done(buf.length === 0 ? "no frame" : `frame opcode ${buf[0] & 0x0f}`);
    };
    sock.on("close", report);
    sock.on("error", () => {});
    setTimeout(() => sock.destroy(), 1500);
  });
}

const CASES = {
  "http: health and the default page": async (port) => {
    const a = await fetch(`http://127.0.0.1:${port}/healthz`);
    const b = await fetch(`http://127.0.0.1:${port}/anything?x=1`);
    return [a.status, a.headers.get("content-type"), await a.text(), b.status, await b.text()];
  },
  "http: two requests on one kept-alive connection": (port) => raw(port, "GET /healthz HTTP/1.1\r\nHost: x\r\n\r\nGET /healthz HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n"),
  "http: a handshake without a key is answered 400": (port) => raw(port, "GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\n\r\n"),
  "http: a handshake of another version is answered 400": (port) => raw(port, "GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 7\r\n\r\n"),
  "ws: text with every width of UTF-8": (port) => session(port, "/ws", (ws) => { ws.send("{\"t\":\"hello\",\"name\":\"Björn​ Ünal 🙂 €\"}"); setTimeout(() => ws.close(1000, "done"), 100); }),
  "ws: binary is answered by its length": (port) => session(port, "/ws", (ws) => { ws.send(Buffer.alloc(1000, 7)); setTimeout(() => ws.close(), 100); }),
  "ws: a message in three fragments": (port) => session(port, "/ws", (ws) => { ws.send("abc", { fin: false }); ws.send("def", { fin: false }); ws.send("ghi", { fin: true }); setTimeout(() => ws.close(), 100); }),
  "ws: exactly the largest message passes": (port) => session(port, "/ws", (ws) => { ws.send("x".repeat(MAX_FRAME)); setTimeout(() => ws.close(), 300); }),
  "ws: one byte more closes with 1009": (port) => session(port, "/ws", (ws) => ws.send("x".repeat(MAX_FRAME + 1))),
  "ws: a text frame that is not UTF-8 closes with 1007": (port) => session(port, "/ws", (ws) => ws.send(Buffer.from([0x7b, 0xff, 0x7d]), { binary: false })),
  "ws: the server closes with 4001 and a reason": (port) => session(port, "/ws", (ws) => ws.send("close:4001")),
  "ws: the server terminates": (port) => session(port, "/ws", (ws) => ws.send("terminate")),
  "ws: the server pings, the client's pong reaches it": (port) => session(port, "/ws", (ws) => { ws.send("ping"); setTimeout(() => ws.close(), 300); }),
  "ws: the client pings, the server's pong reaches it": (port) => session(port, "/ws", (ws) => { ws.ping(); setTimeout(() => ws.close(), 300); }),
  "ws: a thousand messages keep their order": (port) => session(port, "/ws", (ws, seen) => { for (let i = 0; i < 1000; i++) ws.send(`m${i}`); const wait = () => (seen.messages.length >= 1000 ? ws.close() : setTimeout(wait, 20)); wait(); }, 15000).then((s) => ({ ...s, messages: [s.messages.length, s.messages.every((m, i) => m === `m${i}`)] })),
  "ws: a refused upgrade": (port) => session(port, "/ws?refuse=403", () => {}),
  "ws: an upgrade on another path is dropped": (port) => session(port, "/other", () => {}),
  "ws: an unmasked frame from a client closes with 1002": (port) => rawFrame(port, Buffer.from([0x81, 0x02, 0x68, 0x69])),
  "ws: a fragmented ping closes with 1002": (port) => rawFrame(port, Buffer.from([0x09, 0x80, 1, 2, 3, 4])),
  "ws: an unknown opcode closes with 1002": (port) => rawFrame(port, Buffer.from([0x83, 0x80, 1, 2, 3, 4])),
  "ws: two hundred clients at once": async (port) => {
    const all = await Promise.all(Array.from({ length: 200 }, (_, i) => session(port, "/ws", (ws) => { ws.send(`c${i}`); setTimeout(() => ws.close(1000), 400); }, 15000)));
    return [all.filter((s, i) => s.messages[0] === `c${i}` && s.close?.code === 1000).length];
  },
};

// ---- running ----------------------------------------------------------------------------------------------------------

let failures = 0;
const reference = await referenceServer();
const native = await nativeServer();
console.log("part 1: TypeScript clients of ws against the reference server (ws, node:http) and against proof_server (native/net)");
for (const [name, run] of Object.entries(CASES)) {
  const want = JSON.stringify(await run(reference.port));
  const got = JSON.stringify(await run(native.port));
  const same = want === got;
  if (!same) failures++;
  console.log(`  ${same ? "same" : "DIFFERENT"}  ${name}`);
  if (!same) console.log(`      reference: ${want}\n      native/net: ${got}`);
  else console.log(`      ${want.length > 160 ? want.slice(0, 157) + "..." : want}`);
}
reference.close();
native.close();

console.log("part 2: proof_client (native/net) against the TypeScript match server");
const servers = pairs.length > 0 ? pairs : [process.cwd(), ""];
for (let i = 0; i < servers.length; i += 2) {
  const dir = resolve(servers[i]);
  const version = servers[i + 1] || /PROTOCOL_VERSION = (\d+)/.exec(readFileSync(join(dir, "packages/protocol/src/messages.ts"), "utf8"))[1];
  const server = spawn(process.execPath, ["packages/server/src/main.ts", "--port", "0", "--no-log"], { cwd: dir, stdio: ["ignore", "pipe", "inherit"] });
  const url = await new Promise((done) => {
    let out = "";
    server.stdout.on("data", (d) => {
      out += d;
      const m = /(ws:\/\/\S+)/.exec(out);
      if (m) done(m[1]);
    });
  });
  console.log(`  ${dir} (protocol ${version}) at ${url}`);
  for (const [mode, map] of [["1v1", "backstreet"], ["4v4", "district"]]) {
    const code = await new Promise((done) => {
      const client = spawn(join(buildDir, "proof_client"), [url, version, mode, map, "60"], { stdio: ["ignore", "pipe", "inherit"] });
      client.stdout.on("data", (d) => process.stdout.write(String(d).replace(/^/gm, "      ")));
      client.on("close", done);
    });
    if (code !== 0) failures++;
  }
  server.kill("SIGTERM");
}
console.log(failures === 0 ? "interop: every case the same, every client ok" : `interop: ${failures} FAILED`);
process.exit(failures === 0 ? 0 : 1);
