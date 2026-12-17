// The try-out page (account.html): the account panel plus a WebSocket connection of its own, so that party, queue
// and the result of a match can be tried without the game client. It shows how the pieces are wired; the game's
// own connection (src/net.ts) is wired the same way (packages/client/README-accounts.md).
import type { ClientMessage, ServerMessage } from "@cyberlane/protocol";
import { decodeServerMessage, encodeMessage, PROTOCOL_VERSION } from "@cyberlane/protocol";
import "../ui/tokens.css";
import "../ui/components.css";
import "./account.css";
import "./demo.css";
import { helloFields } from "./account.ts";
import { Matchmaking } from "./matchmaking.ts";
import { mountAccountPanel } from "./panel.ts";

const connectionText = document.getElementById("connection") as HTMLElement;
const matchText = document.getElementById("match") as HTMLElement;
const logText = document.getElementById("log") as HTMLElement;

let ws: WebSocket | null = null;
let views = 0;
const lines: string[] = [];

function log(line: string): void {
  lines.push(line);
  if (lines.length > 12) lines.shift();
  logText.textContent = lines.join("\n");
}

function send(msg: ClientMessage): void {
  if (ws && ws.readyState === WebSocket.OPEN) ws.send(encodeMessage(msg));
}

const matchmaking = new Matchmaking(send);

/** What the try-out page knows, for the automated run of this page (scripts/account-smoke.ts). Read-only. */
const hooks = { connected: false, account: false, name: "", views: 0, room: null as unknown, start: null as unknown, result: null as unknown, errors: [] as string[] };
(window as unknown as { __account: typeof hooks }).__account = hooks;

function handle(msg: ServerMessage): void {
  matchmaking.handle(msg);
  switch (msg.t) {
    case "welcome":
      hooks.account = msg.account === true;
      hooks.name = msg.name;
      connectionText.textContent = msg.account ? `connected as ${msg.name} (account)` : `connected as guest ${msg.name}`;
      break;
    case "room":
      hooks.room = msg.room;
      log(`room ${msg.room.code}: ${msg.room.kind ?? "custom"}, ${msg.room.state}${msg.room.ranked ? ", ranked" : ""}`);
      break;
    case "lobby":
      hooks.room = null;
      break;
    case "start":
      hooks.start = { mode: msg.match.modeId, map: msg.match.mapId, team: msg.match.team, roster: msg.match.roster.map((r) => r.name) };
      views = 0;
      matchText.textContent = `Match started: ${msg.match.modeId} on ${msg.match.mapId}, you are on team ${msg.match.team}. Players: ${msg.match.roster.map((r) => r.name).join(", ")}.`;
      log("match started");
      break;
    case "view":
      views++;
      hooks.views = views;
      if (views % 50 === 0) matchText.textContent = `${matchText.textContent?.split(" Views:")[0] ?? ""} Views: ${views}.`;
      break;
    case "result":
      hooks.result = msg.result;
      log(`result: ${msg.result.outcome}`);
      // The match is over; leave the room so that the next search can start, and show the new history and tier.
      send({ t: "leave" });
      void panel.refresh();
      break;
    case "error":
      hooks.errors.push(msg.code);
      log(`refused: ${msg.code}`);
      break;
    default:
      break;
  }
}

/** Opens the connection: with a ticket if signed in, as a guest otherwise. Called again whenever the account changes. */
async function connect(): Promise<void> {
  if (ws) {
    ws.onclose = null;
    ws.close();
    ws = null;
  }
  hooks.connected = false;
  matchmaking.disconnected();
  connectionText.textContent = "connecting ...";
  let fields: { ticket?: string } = {};
  try {
    fields = await helloFields();
  } catch {
    connectionText.textContent = "the server cannot be reached";
    return;
  }
  const socket = new WebSocket(`${location.protocol === "https:" ? "wss" : "ws"}://${location.host}/ws`);
  ws = socket;
  socket.onopen = () => {
    hooks.connected = true;
    socket.send(encodeMessage({ t: "hello", v: PROTOCOL_VERSION, name: "Guest", ...fields }));
  };
  socket.onmessage = (ev) => {
    const msg = typeof ev.data === "string" ? decodeServerMessage(ev.data) : null;
    if (msg) handle(msg);
  };
  socket.onclose = (ev) => {
    if (ws !== socket) return;
    hooks.connected = false;
    matchmaking.disconnected();
    connectionText.textContent = ev.code === 4001 ? "the connection was closed: signed out, or signed in on another connection" : "not connected";
  };
}

const panel = mountAccountPanel(document.getElementById("account") as HTMLElement, {
  matchmaking,
  onAccount: () => void connect(),
});
void connect();
