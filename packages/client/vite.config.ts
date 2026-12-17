// Vite configuration of the browser client. `npm run dev` (scripts/dev.ts) adds the WebSocket proxy to the match
// server it starts; `npm run build` writes dist/, which `npm start` serves together with the match server.
// Assets stay in art/: the dev server reads them from there (fs.allow), the build copies exactly the files the
// client imports (figure models, sounds, music, voice lines; see src/assets.ts) and writes the picker's portraits,
// which scripts/portraits.ts cuts from the figures' texture atlases.
import { readFileSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { defineConfig } from "vite";
import { gzAssetsPlugin } from "./scripts/gzAssets.ts";
import { portraitsPlugin } from "./scripts/portraits.ts";
import { deliveryPlugin } from "./scripts/delivery.ts";

const here = dirname(fileURLToPath(import.meta.url));
const repo = resolve(here, "..", "..");
const figureIds = Object.keys((JSON.parse(readFileSync(resolve(repo, "art/models/operatives/operatives_table.json"), "utf8")) as { figures: Record<string, unknown> }).figures);

export default defineConfig({
  root: here,
  clearScreen: false,
  plugins: [gzAssetsPlugin(), portraitsPlugin(repo, figureIds), deliveryPlugin()],
  server: {
    host: "127.0.0.1",
    port: 5173,
    strictPort: false,
    open: false,
    fs: { allow: [repo] },
  },
  preview: { host: "127.0.0.1", open: false },
  // The script host runs in a module worker (src/scripts/worker.ts), built into dist like everything else.
  worker: { format: "es" },
  build: {
    outDir: resolve(here, "dist"),
    emptyOutDir: true,
    target: "es2022",
    chunkSizeWarningLimit: 2000,
    // Sounds and models are fetched as files (decoded on demand); none is inlined into the scripts.
    assetsInlineLimit: (file: string) => (/\.(ogg|mp3|glb)$/.test(file) ? false : undefined),
  },
});
