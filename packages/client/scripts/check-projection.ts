// From the repository root, run node packages/client/scripts/check-projection.ts.
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { resolve } from "node:path";
import { createServer } from "vite";
import { launchChrome, Tab } from "./cdp.ts";
import type { measure } from "./projection/measure.ts";

const work = resolve("tmp/match");
const output = resolve(work, process.env.PROJECTION_REPORT ?? "projection.json");
mkdirSync(work, { recursive: true });
const profile = mkdtempSync(resolve(work, "chrome-projection-"));
const server = await createServer({
  configFile: false, root: resolve("."), logLevel: "error", server: { host: "127.0.0.1", port: 0 },
  plugins: [{
    name: "projection-check",
    configureServer(vite) {
      vite.middlewares.use("/projection-check", (_request, response) => {
        response.setHeader("Content-Type", "text/html");
        response.end("<!doctype html><title>Projection check</title>");
      });
    },
  }],
});

await server.listen();
try {
  const { chrome, devtools } = await launchChrome(profile, "1600,900", [
    "--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist",
  ]);
  try {
    const tab = await Tab.open(devtools);
    await tab.send("Page.navigate", { url: server.resolvedUrls!.local[0] + "projection-check" });
    await tab.waitFor("document.title === 'Projection check'", "projection page");
    const kit = JSON.parse(readFileSync("art/world/world_table.json", "utf8"));
    delete kit._doc;
    const report: Record<string, Awaited<ReturnType<typeof measure>>> = {};
    for (const id of ["district", "backstreet"]) {
      const map = JSON.parse(readFileSync("content/maps/" + id + ".json", "utf8"));
      report[id] = await tab.eval(`import('/packages/client/scripts/projection/measure.ts')
        .then(m => m.measure(${JSON.stringify(map)}, ${JSON.stringify(kit)}, '/art/world/gen/plates'))`);
    }
    writeFileSync(output, JSON.stringify(report, null, 2));
    for (const [id, rows] of Object.entries(report)) {
      const worst = rows.reduce((a, b) => a.invalid > b.invalid || (a.invalid === b.invalid && a.max > b.max) ? a : b);
      console.log(id, worst);
      if (!rows.some(r => r.count > 1000) || rows.some(r => r.invalid > 0)) process.exitCode = 1;
    }
    tab.close();
  } finally {
    if (chrome.pid) process.kill(-chrome.pid, "SIGKILL");
  }
} finally {
  await server.close();
  rmSync(profile, { recursive: true, force: true });
}
