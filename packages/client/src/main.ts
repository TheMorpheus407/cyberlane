// Entry point: connection, lobby, and the match view when a match starts.
import "./ui/tokens.css";
import "./ui/components.css";
import "./style.css";
import "./ui/menu.css";
import "./audio/sound.css";
import "./account/account.css";
import "./ui/loading.css";
import type { ServerMessage } from "@cyberlane/protocol";
import { Matchmaking, resultText } from "./account/matchmaking.ts";
import { GLTFLoader } from "three/examples/jsm/loaders/GLTFLoader.js";
import { ANNOUNCER_URLS, FIGURE_URLS, kitReducedUrls, kitUrls, MUSIC_URLS, SFX_URLS, STRUCTURE_URLS, UNIT_URLS, VOICE_URLS } from "./assets.ts";
import { worldQuality } from "./game/render/quality.ts";
import { rendererName } from "./game/render/rendererProbe.ts";
import { modelTier } from "./game/world/modelTier.ts";
import { AudioEngine } from "./audio/engine.ts";
import { FIGURE_TABLE } from "./figureTable.ts";
import { FigureLibrary } from "./game/figures.ts";
import { Game } from "./game/game.ts";
import { fetchGltf, glbStats } from "./game/glb.ts";
import { MatchLoader } from "./game/loading/matchLoader.ts";
import { WorldLibrary } from "./game/worldLibrary.ts";
import { KeyMap } from "./keybindings.ts";
import { Lobby } from "./lobby.ts";
import { Net } from "./net.ts";
import { ScriptCenter } from "./scripts/center.ts";
import { ScriptSection } from "./scripts/lobbyPanel.ts";
import { loadSettings } from "./settings.ts";

const lobbyRoot = document.getElementById("lobby") as HTMLElement;
const gameRoot = document.getElementById("game") as HTMLElement;
const net = new Net();
const keys = new KeyMap();
const settings = loadSettings();
// Room for every file of a match in the resource timing list (the smoke run measures what a match loads).
performance.setResourceTimingBufferSize(2000);
// Sound waits for the first input (browser rule); the menu music is asked for now and starts then.
const audio = new AudioEngine({ sfx: SFX_URLS, music: MUSIC_URLS, voices: VOICE_URLS, announcer: ANNOUNCER_URLS }, settings);
audio.music("menu");
// Figures are fetched when a match needs them and kept for the next one.
const figures = settings.figures ? new FigureLibrary({ table: FIGURE_TABLE, urls: FIGURE_URLS, load: fetchGltf }) : null;
// The world (kit map, structures, Drones and neutrals): fetched from the room on (the map is known there), kept for
// the next match; the match draws the graybox until its parts are there.
// The kit's model tier follows the quality the page starts with (the library keeps what it loaded for the next match).
const kitTier = modelTier(worldQuality(settings.worldQuality, rendererName()));
const world = settings.world ? new WorldLibrary({ urls: { kit: kitUrls(kitTier), kitReduced: kitReducedUrls(kitTier), structures: STRUCTURE_URLS, units: UNIT_URLS } }) : null;
// Party, queue and the result of queue matches (M7). It owns no connection: it sends through `net` and is fed
// every message below.
const matchmaking = new Matchmaking((m) => net.send(m));
// Scripts: the player's packages, what the room is told about the chosen one, and the script of the running
// match. The script host itself is loaded when the section is opened or a package was chosen earlier.
const scripts = new ScriptCenter(net);
const scriptSection = new ScriptSection(scripts);
const lobby = new Lobby(lobbyRoot, net, {
  settings,
  keys,
  onSound: (s) => audio.apply(s),
  onPreviewAnnouncer: (v) => audio.previewAnnouncer(v),
  onPreviewOperative: (id) => audio.previewOperative(id),
  matchmaking,
  scripts: scriptSection.element,
  scriptKeys: () => scripts.chosenKeys(),
});
let chosenScript = scripts.library?.selected?.id ?? null;
scripts.onChange(() => {
  const now = scripts.library?.selected?.id ?? null;
  if (now === chosenScript) return;
  chosenScript = now;
  lobby.refresh();
});
// What a queue match did to the rating, shown over the end screen of the match view (the end screen itself belongs
// to the match view and knows nothing about accounts).
const resultBanner = document.createElement("div");
resultBanner.className = "match-result hidden";
document.body.appendChild(resultBanner);
let game: Game | null = null;
/** The match's loading screen, from its start until the match ends (src/game/loading/). */
let loader: MatchLoader | null = null;
const errors: string[] = [];

function leaveGame(): void {
  loader?.dispose();
  loader = null;
  game?.dispose();
  game = null;
  // The match is over for this page: its script ends, and the packages can be changed again.
  scripts.endMatch();
  audio.music("menu");
  gameRoot.classList.add("hidden");
  resultBanner.classList.add("hidden");
  // A queue room is over with its match (it cannot be restarted): going back to the lobby leaves it, so that the
  // next search can start. Leaving while the match still runs is the player's decision and counts as a defeat.
  if (lobby.inRoom?.kind === "queue") net.send({ t: "leave" });
  lobby.show();
}

function startGame(msg: Extract<ServerMessage, { t: "start" }>): void {
  game?.dispose();
  gameRoot.classList.remove("hidden");
  lobby.hide();
  // The match start locks the chosen script package: from here on nothing can be loaded or changed.
  const matchScripts = scripts.beginMatch(msg.match);
  game = new Game({ root: gameRoot, net, match: msg.match, settings, keys, world, figures, audio, scripts: matchScripts, onLeave: leaveGame });
  loader?.dispose();
  loader = new MatchLoader({ root: document.body, match: msg.match, game, world, figures, send: (m) => net.send(m) });
}

net.on((msg) => {
  matchmaking.handle(msg);
  // The room is told which script package this client will run (and told again when the level or the choice changes).
  if (msg.t === "welcome") scripts.welcomed();
  else if (msg.t === "room") scripts.roomChanged(msg.room);
  else if (msg.t === "lobby") scripts.roomChanged(null);
  if (msg.t === "result") {
    // The server booked the match: show what it did, and read the account again (tier, history).
    resultBanner.textContent = resultText(msg.result);
    resultBanner.classList.toggle("hidden", game === null);
    lobby.refreshAccount();
  } else if (msg.t === "welcome" && msg.account !== true && lobby.account) {
    // The server says this connection is a guest's while the page thinks it is signed in: the session ran out,
    // or the ticket could not be fetched. The account is read again; the lobby offers to reconnect.
    lobby.refreshAccount();
  }
  if (msg.t === "start") {
    resultBanner.classList.add("hidden");
    if (game && !game.ended && game.match.seat === msg.match.seat && game.match.mapId === msg.match.mapId) {
      game.onMessage(msg); // reconnect into the same match
    } else {
      startGame(msg);
    }
  } else if (msg.t === "loading") {
    loader?.onStatus(msg.loading);
  } else if (msg.t === "view" || msg.t === "ack" || (msg.t === "error" && msg.n !== undefined)) {
    game?.onMessage(msg);
  } else if (msg.t === "room" && world) {
    // In a room: the parts every map shares (block edges, floors, roofs, structures, lane Drones) start loading.
    world.prefetch();
  }
  lobby.onMessage(msg);
});
net.onStatus((status) => {
  // A search and a party do not survive a dropped connection on the server, so they are not shown either.
  if (status === "closed") matchmaking.disconnected();
  if (status === "closed") scripts.disconnected();
  if (lobby.visible) lobby.show();
});
matchmaking.onChange(() => {
  if (lobby.visible) lobby.show();
});
net.connect(lobby.name.trim() || "Player");

window.addEventListener("error", (e) => errors.push(String(e.message)));
const pointers: string[] = [];
window.addEventListener(
  "pointerdown",
  (e) => {
    const t = e.target as HTMLElement | null;
    pointers.push(`${e.button}:${t?.tagName ?? "?"}.${t?.className ?? ""}`);
    if (pointers.length > 20) pointers.shift();
  },
  { capture: true },
);

// Read-only hooks for the automated smoke run (packages/client/scripts/smoke.ts).
(window as unknown as Record<string, unknown>).__cyber = {
  net,
  errors,
  pointers,
  get inGame() {
    return game !== null;
  },
  get room() {
    return lobby.inRoom;
  },
  game: () => game,
  loading: () => loader?.state ?? null,
  audio,
  figures,
  world,
  glbStats,
  matchmaking,
  scripts,
  get account() {
    return lobby.account;
  },
  /** For scripts/renderPortraits.ts: the bust of a figure as a PNG data URL (the module is loaded only then). */
  portrait: (id: string, size?: number) => (figures ? import("./game/portraitRender.ts").then((m) => m.renderPortrait(figures, id, size)) : Promise.resolve(null)),
};
