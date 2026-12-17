// A guest that says what it is told to a match server and prints what comes back, shortened; for looking at a
// server by hand.   node native/tests/server/milestone/talk.mjs <ws url> <seconds> '<json>' '<json>' ...
import { WebSocket } from "ws";

const [url, seconds, ...frames] = process.argv.slice(2);
const ws = new WebSocket(url, { perMessageDeflate: false });
ws.on("open", () => {
  let delay = 0;
  for (const f of frames) setTimeout(() => { console.log("> " + f); ws.send(f); }, (delay += 300));
});
ws.on("message", (d) => console.log("< " + String(d).slice(0, 260)));
ws.on("close", (code, reason) => console.log(`closed ${code} ${reason}`));
ws.on("error", (e) => console.log("error " + e.message));
setTimeout(() => process.exit(0), Number(seconds) * 1000);
