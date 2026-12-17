import { createBot, type Bot } from "@cyberlane/botclient";
import { PROTOCOL_VERSION, ViewDecoder, type ServerMessage } from "@cyberlane/protocol";
import { WebSocket } from "ws";

// A second ordinary guest chooses the contested lane. Every order goes through the server's public socket.
export function joinOpponent(url: string, code: string): Promise<WebSocket> {
  const socket = new WebSocket(url);
  const decoder = new ViewDecoder();
  let bot: Bot | undefined;
  let sequence = 0;
  return new Promise((resolve, reject) => {
    const timeout = setTimeout(() => { socket.close(); reject(new Error("Opponent could not join")); }, 10000);
    socket.once("error", reject);
    socket.on("open", () => socket.send(JSON.stringify({ t: "hello", v: PROTOCOL_VERSION, name: "Burst Bot" })));
    socket.on("message", data => {
      const msg = JSON.parse(String(data)) as ServerMessage;
      if (msg.t === "welcome") socket.send(JSON.stringify({ t: "join", code }));
      if (msg.t === "room") { clearTimeout(timeout); resolve(socket); }
      if (msg.t === "start") {
        socket.send(JSON.stringify({ t: "ready" }));
        const match = msg.match;
        bot = createBot("burst", { ...match, teamSize: match.mode.teamSize, slot: match.seat % match.mode.teamSize, seed: 88, lane: "bottom" });
      }
      if (msg.t === "view" && bot) {
        const view = decoder.apply(msg);
        if (view) for (const cmd of bot.onWindow(view)) socket.send(JSON.stringify({ t: "cmd", n: ++sequence, cmd }));
      }
    });
  });
}
