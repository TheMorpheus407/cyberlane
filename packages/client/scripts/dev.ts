// npm run dev: starts the match server and the Vite dev server in this one process, prints the address and opens
// no browser. Ctrl+C stops both. CYBERLANE_PORT sets the match server's port (default: any free port; the
// client reaches it through Vite's /ws and /api proxies, so the port does not matter to the browser).
//
// The match server runs with accounts (M7), against a database file under tmp/ of the repository (ignored by git),
// so that sign-in, rating and queue can be tried locally. Passkeys are bound to a domain name, and "localhost" is
// the one name a browser accepts without https, so the page has to be opened as http://localhost:<port>, not as
// 127.0.0.1. For that reason the Vite port is fixed (CYBERLANE_DEV_PORT, default 5173): the account server must
// know the page's exact origin before it starts.
//   ACCOUNTS_DB        another database file
//   CYBERLANE_GUESTS=1 start without accounts, as before M7
import { mkdirSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { createServer } from "vite";
import { startServer } from "@cyberlane/server";

const here = dirname(fileURLToPath(import.meta.url));
const repo = join(here, "..", "..", "..");
const logDir = join(here, "..", "..", "server", "out", "matches");
const devPort = Number(process.env.CYBERLANE_DEV_PORT ?? 5173);
const origin = `http://localhost:${devPort}`;
const guestsOnly = process.env.CYBERLANE_GUESTS === "1";
const dbPath = process.env.ACCOUNTS_DB ?? join(repo, "tmp", "accounts-dev.db");
if (!guestsOnly) mkdirSync(dirname(dbPath), { recursive: true });

const game = await startServer({
  port: Number(process.env.CYBERLANE_PORT ?? 0),
  logDir,
  ...(guestsOnly
    ? {}
    : {
        accounts: { dbPath, rpId: "localhost", origins: [origin], serverName: "local development server" },
        // Every request reaches the match server through Vite's proxy; the proxy adds the caller's address.
        trustProxy: true,
      }),
});
const target = `127.0.0.1:${game.port}`;
const vite = await createServer({
  configFile: join(here, "..", "vite.config.ts"),
  server: {
    open: false,
    port: devPort,
    strictPort: !guestsOnly,
    proxy: { "/ws": { target: `ws://${target}`, ws: true }, "/api": { target: `http://${target}`, xfwd: true } },
  },
});
try {
  await vite.listen();
} catch (err) {
  await game.close();
  console.error(`The dev server could not take port ${devPort} (${err instanceof Error ? err.message : String(err)}).`);
  console.error("Accounts need a fixed address. Free the port, or set CYBERLANE_DEV_PORT, or start with CYBERLANE_GUESTS=1.");
  process.exit(1);
}
console.log("");
console.log(`  Cyberlane is running. Open ${guestsOnly ? (vite.resolvedUrls?.local[0] ?? `http://127.0.0.1:${devPort}/`) : `${origin}/`} in a browser.`);
console.log(`  Match server ${game.wsUrl} (proxied as /ws${guestsOnly ? "" : " and /api"}), command logs in ${logDir}`);
if (!guestsOnly) {
  console.log(`  Accounts in ${dbPath}; passkeys are bound to "localhost", so use the address above, not 127.0.0.1.`);
}
console.log("  Ctrl+C stops both.");
console.log("");

let stopping = false;
async function stop(): Promise<void> {
  if (stopping) return;
  stopping = true;
  await Promise.allSettled([vite.close(), game.close()]);
  process.exit(0);
}
process.on("SIGINT", () => void stop());
process.on("SIGTERM", () => void stop());
