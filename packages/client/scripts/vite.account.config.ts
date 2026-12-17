// Vite configuration of the account try-out page (account.html). It is built on its own into out/account-demo, so
// that the game's build (vite.config.ts, dist/) is untouched. `npm run accounts:demo` and `npm run accounts:smoke`
// build with this file.
import { dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { defineConfig } from "vite";

const client = resolve(dirname(fileURLToPath(import.meta.url)), "..");

export const ACCOUNT_DEMO_DIR = resolve(client, "out", "account-demo");

export default defineConfig({
  root: client,
  clearScreen: false,
  logLevel: "warn",
  build: {
    outDir: ACCOUNT_DEMO_DIR,
    emptyOutDir: true,
    target: "es2022",
    rollupOptions: { input: resolve(client, "account.html") },
  },
});
