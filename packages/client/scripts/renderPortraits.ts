// Writes the figure picker's portraits: a bust of each of the ten Operatives rendered from its model with the
// match's own shading (src/game/portraitRender.ts), 256 px square with a transparent ground, into
// packages/client/portraits/<id>.png. The files are kept in the repository; scripts/portraits.ts serves them in
// the dev server and copies them into the build. Run it again when a model or the toon shading changes.
//
//   node packages/client/scripts/renderPortraits.ts          (builds the client first)
//   PORTRAIT_BUILD=0 PORTRAIT_DIST=tmp/look-dist node packages/client/scripts/renderPortraits.ts
//
// Headless Chromium on the GPU, no window. Everything it starts, it stops.
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import { startServer } from "@cyberlane/server";
import { launchChrome, Tab } from "./cdp.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const outDir = join(clientDir, "portraits");
const DIST = process.env.PORTRAIT_DIST ?? join(repo, "tmp", "portrait-dist");
const SIZE = Number(process.env.PORTRAIT_SIZE ?? 256);

const ids = Object.keys((JSON.parse(readFileSync(join(repo, "art/models/operatives/operatives_table.json"), "utf8")) as { figures: Record<string, unknown> }).figures);
mkdirSync(outDir, { recursive: true });
const tmp = mkdtempSync(join(tmpdir(), "cyberlane-portraits-"));
let pid: number | undefined;
let code = 0;
try {
  if (process.env.PORTRAIT_BUILD !== "0") await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
  const server = await startServer({ port: 0, speed: 1, staticDir: DIST, logDir: join(tmp, "logs"), log: () => {} });
  const { chrome, devtools } = await launchChrome(join(tmp, "profile"), "800,600", ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist", "--hide-scrollbars"]);
  pid = chrome.pid;
  const tab = await Tab.open(devtools);
  await tab.send("Page.enable");
  await tab.send("Page.navigate", { url: `${server.httpUrl}?mute=1` });
  await tab.waitFor("window.__cyber && window.__cyber.portrait", "the page", 30000);
  for (const id of ids) {
    const url = await tab.eval<string | null>(`window.__cyber.portrait(${JSON.stringify(id)}, ${SIZE})`);
    if (!url) {
      console.error(`no portrait for ${id}`);
      code = 1;
      continue;
    }
    writeFileSync(join(outDir, `${id}.png`), Buffer.from(url.slice(url.indexOf(",") + 1), "base64"));
    console.log(`portraits/${id}.png`);
  }
  // A contact sheet for looking at all ten at once (not shipped).
  const sheet = join(clientDir, "shots", "look", "portraits-sheet.png");
  mkdirSync(dirname(sheet), { recursive: true });
  const ff = spawnSync("ffmpeg", ["-y", "-loglevel", "error", ...ids.flatMap((id) => ["-i", join(outDir, `${id}.png`)]), "-filter_complex", `color=c=0x10162a:s=${SIZE * 5}x${SIZE * 2}[bg];${ids.map((_, i) => `[${i}:v]`).join("")}xstack=inputs=${ids.length}:layout=${ids.map((_, i) => `${(i % 5) * SIZE}_${Math.floor(i / 5) * SIZE}`).join("|")}[fg];[bg][fg]overlay=format=auto`, "-frames:v", "1", sheet], { encoding: "utf8" });
  if (ff.status !== 0) console.error(`contact sheet: ${ff.stderr}`);
  tab.close();
  await server.close();
} finally {
  if (pid) {
    try {
      process.kill(-pid, "SIGKILL");
    } catch {
      // gone
    }
  }
  rmSync(tmp, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
process.exit(code);
