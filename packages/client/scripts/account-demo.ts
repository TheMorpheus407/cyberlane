// npm run accounts:demo: builds the account try-out page and starts a match server with accounts that serves it.
// Prints the address and opens no browser. Ctrl+C stops it.
//
//   CYBERLANE_PORT   port (default 8788)
//   ACCOUNTS_DB      database file (default packages/server/out/accounts-demo.db, ignored by git)
//
// Open the page as http://localhost:<port>/account.html, not as 127.0.0.1: passkeys are bound to a domain name, and
// "localhost" is the one name browsers accept without https.
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import { startServer } from "@cyberlane/server";
import { ACCOUNT_DEMO_DIR } from "./vite.account.config.ts";

const here = dirname(fileURLToPath(import.meta.url));
const port = Number(process.env.CYBERLANE_PORT ?? 8788);
const dbPath = process.env.ACCOUNTS_DB ?? join(here, "..", "..", "server", "out", "accounts-demo.db");

await build({ configFile: join(here, "vite.account.config.ts") });
const server = await startServer({
  port,
  host: "127.0.0.1",
  staticDir: ACCOUNT_DEMO_DIR,
  logDir: null,
  accounts: { dbPath, rpId: "localhost", origins: [`http://localhost:${port}`], serverName: "local try-out server" },
});
console.log("");
console.log(`  Account try-out page: http://localhost:${port}/account.html`);
console.log(`  Accounts in ${dbPath}; passkeys are bound to "localhost".`);
console.log("  Ctrl+C stops the server.");
console.log("");

let stopping = false;
async function stop(): Promise<void> {
  if (stopping) return;
  stopping = true;
  await server.close();
  process.exit(0);
}
process.on("SIGINT", () => void stop());
process.on("SIGTERM", () => void stop());
