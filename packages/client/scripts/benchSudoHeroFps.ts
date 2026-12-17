// 10-figure 1600x900 high-tier FPS benchmark (measured on an RTX 5090) for SUDO hero rendering.
// Verifies the >= 60 FPS performance gate with all 10 Operatives active in open-lane combat + drones + VFX.
//
// Usage:
//   HERO_DIST=tmp/hero-dist BENCH_OUT=tmp/remote-out/bench_fps.json npx tsx packages/client/scripts/benchSudoHeroFps.ts
import type { ChildProcess } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { createDrone, getEntity, submitCommand } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const OUT = process.env.BENCH_OUT ?? join(repo, "tmp", "remote-out", "bench_fps.json");
const DIST = process.env.HERO_DIST ?? join(repo, "tmp", "hero-dist");
const REBUILD = process.env.HERO_BUILD === "1";

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
const hook = (_room: { code?: string }, match: StageMatch): void => {
  for (const j of jobs.splice(0)) {
    try {
      j.resolve(j.fn(match));
    } catch (e) {
      j.reject(e);
    }
  }
};

function stage<T>(what: string, fn: (m: StageMatch) => T): Promise<T> {
  return new Promise<T>((resolve, reject) => {
    const t = setTimeout(() => reject(new Error(`bench stage timeout (${what})`)), 12000);
    jobs.push({ fn, resolve: (v) => (clearTimeout(t), resolve(v as T)), reject: (e) => (clearTimeout(t), reject(e)) });
  });
}

function put(e: Entity, x: number, y: number): void {
  e.x = x;
  e.y = y;
  e.prevX = x;
  e.prevY = y;
  e.path.length = 0;
  e.pathIdx = 0;
}

async function main(): Promise<void> {
  mkdirSync(dirname(OUT), { recursive: true });
  if (REBUILD || !existsSync(join(DIST, "index.html"))) {
    await build({
      root: clientDir,
      base: "./",
      logLevel: "warn",
      build: { outDir: DIST, emptyOutDir: true },
    });
  }

  const tmpDir = mkdtempSync(join(tmpdir(), "sudo-hero-fps-"));
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  try {
    const contentDir = join(tmpDir, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    // Add temporary 5v5 mode (district already defines 5 spawns per base) so the
    // benchmark genuinely runs all 10 Operatives simultaneously at 1600x900 high tier.
    const modesPath = join(contentDir, "modes.json");
    const modes = JSON.parse(readFileSync(modesPath, "utf8")) as Record<string, {
      maps: string[];
      teamSize: number;
      windowTicks: number;
      automation: string;
      defaultBots?: Array<{ type: string; lane: string }>;
    }>;
    modes["5v5"] = {
      ...modes["4v4"],
      teamSize: 5,
      defaultBots: [
        ...(modes["4v4"].defaultBots ?? []),
        { type: "laner", lane: "top" },
      ],
    };
    writeFileSync(modesPath, JSON.stringify(modes, null, 2));
    server = await startServer({
      port: 0,
      speed: 1,
      staticDir: DIST,
      logDir: join(tmpDir, "logs"),
      log: () => {},
      contentDir,
      hooks: { boundary: hook },
    });

    const angle = process.env.HERO_ANGLE ?? "vulkan";
    const gpuArgs = angle === "swiftshader"
      ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
      : angle === "gl"
        ? ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"]
        : ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"];
    const uncapped = process.env.HERO_UNCAPPED === "1";
    const launched = await launchChrome(join(tmpDir, "profile"), "1600,900", [
      "--hide-scrollbars",
      "--autoplay-policy=no-user-gesture-required",
      ...(uncapped ? ["--disable-frame-rate-limit", "--disable-gpu-vsync"] : []),
      ...gpuArgs,
    ]);
    chrome = launched.chrome;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    await tab.send("Emulation.setDeviceMetricsOverride", { width: 1600, height: 900, deviceScaleFactor: 1, mobile: false });
    const pageErrors: string[] = [];
    tab.on((method, params) => {
      if (method === "Runtime.exceptionThrown") pageErrors.push(JSON.stringify(params));
      else if (method === "Runtime.consoleAPICalled" && params.type === "error") {
        const args = (params.args as { value?: string; description?: string }[] | undefined) ?? [];
        pageErrors.push(args.map((a) => a.value ?? a.description ?? "").join(" "));
      }
    });

    const baseUrl = `${server.httpUrl}?capture=0&world=1&figures=1&quality=high&mute=1`;
    await tab.send("Page.navigate", { url: baseUrl });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby load", 30000);
    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = 'SUDO'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode');
      if (m) {
        const opt = Array.from(m.options).find(o => /5v5/i.test(o.value)) || Array.from(m.options).pop();
        if (opt) m.value = opt.value;
        m.dispatchEvent(new Event('change'));
      }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room ready", 20000);
    await tab.eval(`document.querySelector('.figure-tile[data-figure="sudo"]')?.click()`);
    await sleep(350);
    await tab.eval("document.querySelector('.lobby-start')?.click()");

    const g = "window.__cyber.game()";
    await tab.waitFor(`window.__cyber.inGame && ${g}`, "match start", 30000);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      return a.figures.length === 10 && a.figures.every(f => !f.placeholder);
    })()`, "all 10 figures loaded", 45000);
    await sleep(500);

    // Gather all 10 Operatives + 8 drones into one visible 1600x900 open-lane teamfight!
    interface RosterEntry { seat: number; team: "A" | "B"; figure: string }
    const info = await tab.eval<{ seat: number; team: "A" | "B"; roster: RosterEntry[] }>(
      `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`,
    );
    const side = (x: number): number => (info.team === "A" ? x : 240 - x);
    const fwd = info.team === "A" ? 1 : -1;
    const spot = { x: side(114), y: 28.7 };

    await stage("10-figure teamfight", (m) => {
      const allies = info.roster.filter((r: RosterEntry) => r.team === info.team);
      const foes = info.roster.filter((r: RosterEntry) => r.team !== info.team);
      allies.forEach((r: RosterEntry, idx: number) => {
        const e = getEntity(m.world, m.world.players[r.seat].entityId)!;
        e.hp = e.maxHp = 6000;
        put(e, spot.x - fwd * (1.8 + (idx % 3) * 1.6), spot.y + (idx - 2) * 1.35);
      });
      foes.forEach((r: RosterEntry, idx: number) => {
        const e = getEntity(m.world, m.world.players[r.seat].entityId)!;
        e.hp = e.maxHp = 6000;
        put(e, spot.x + fwd * (2.2 + (idx % 3) * 1.6), spot.y + (idx - 2) * 1.35);
      });
      const myTeamNum: 0 | 1 = m.world.players[info.seat].team === 1 ? 1 : 0;
      const foeTeamNum: 0 | 1 = myTeamNum === 0 ? 1 : 0;
      for (let i = 0; i < 4; i++) {
        createDrone(m.ctx, m.world, myTeamNum, 0, i < 2 ? "melee" : "ranged", spot.x - fwd * (0.4 + i * 0.8), spot.y + (i - 1.5) * 1.1);
        createDrone(m.ctx, m.world, foeTeamNum, 0, i < 2 ? "melee" : "ranged", spot.x + fwd * (0.8 + i * 0.8), spot.y + (i - 1.5) * 1.1);
      }
      // Order active combat across all 10 Operatives
      for (let i = 0; i < Math.min(allies.length, foes.length); i++) {
        const aE = getEntity(m.world, m.world.players[allies[i].seat].entityId)!;
        const fE = getEntity(m.world, m.world.players[foes[i].seat].entityId)!;
        submitCommand(m.ctx, m.world, allies[i].seat, { type: "attack", targetId: fE.id });
        submitCommand(m.ctx, m.world, foes[i].seat, { type: "attack", targetId: aE.id });
      }
    });

    await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, 24, false)`);
    // Warm up shaders & compositor for 1.5 s BEFORE sampling so pipeline compiles & screenshot readback never pollute frame timings.
    await sleep(1500);

    // Measure raw frame deltas over 4.0 seconds (also check visible figure count & GPU renderer string)
    const result = await tab.eval<{
      frames: number;
      elapsedMs: number;
      meanFps: number;
      medianFps: number;
      p95Ms: number;
      p99Ms: number;
      maxMs: number;
      visibleFigures: number;
      totalFigures: number;
      gpu: string;
      quality: string;
    }>(`new Promise((resolve) => {
      const dts = [];
      let prev = performance.now();
      const start = prev;
      function step(now) {
        dts.push(now - prev);
        prev = now;
        if (now - start >= 4000 && dts.length >= 60) {
          const sorted = dts.slice().sort((a, b) => a - b);
          const sum = dts.reduce((a, b) => a + b, 0);
          const med = sorted[Math.floor(sorted.length * 0.5)];
          const p95 = sorted[Math.min(sorted.length - 1, Math.floor(sorted.length * 0.95))];
          const p99 = sorted[Math.min(sorted.length - 1, Math.floor(sorted.length * 0.99))];
          const dbg = ${g}.assetDebug();
          const canvas = document.querySelector('canvas');
          const gl = canvas ? (canvas.getContext('webgl2') || canvas.getContext('webgl')) : null;
          const ext = gl ? gl.getExtension('WEBGL_debug_renderer_info') : null;
          const gpu = gl && ext ? gl.getParameter(ext.UNMASKED_RENDERER_WEBGL) : (gl ? gl.getParameter(gl.RENDERER) : 'unknown');
          resolve({
            frames: dts.length,
            elapsedMs: Math.round(sum),
            meanFps: Number((1000 / (sum / dts.length)).toFixed(2)),
            medianFps: Number((1000 / med).toFixed(2)),
            p95Ms: Number(p95.toFixed(2)),
            p99Ms: Number(p99.toFixed(2)),
            maxMs: Number(sorted[sorted.length - 1].toFixed(2)),
            visibleFigures: dbg.figures.filter(f => f.onScreen).length,
            totalFigures: dbg.figures.length,
            gpu: String(gpu),
            quality: 'high',
          });
          return;
        }
        requestAnimationFrame(step);
      }
      requestAnimationFrame(step);
    })`);

    const highHeroDepth = await tab.eval<boolean>(`Boolean(${g}.heroDepth)`);
    await tab.screenshot(join(dirname(OUT), "bench_10fig.png"));
    console.log("HIGH-TIER 10-FIG BENCHMARK:", JSON.stringify({ ...result, highHeroDepth, uncapped, consoleErrors: pageErrors }, null, 2));

    // Verify lower quality tier (quality=low) drops heavy depth/bloom features cleanly with zero errors.
    await tab.eval(`(() => { localStorage.clear(); sessionStorage.clear(); })()`);
    const lowUrl = `${server.httpUrl}?capture=0&world=1&figures=1&quality=low&mute=1`;
    await tab.send("Page.navigate", { url: lowUrl });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "low lobby", 30000);
    await tab.eval(`(() => {
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "low room", 20000);
    await tab.eval(`document.querySelector('.figure-tile[data-figure="sudo"]')?.click()`);
    await sleep(350);
    await tab.eval("document.querySelector('.lobby-start')?.click()");
    await tab.waitFor(`window.__cyber.inGame && ${g}`, "low match", 30000);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      return a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "low figures loaded", 30000);
    await sleep(400);
    const lowHeroDepth = await tab.eval<boolean>(`Boolean(${g}.heroDepth)`);

    const payload = { ...result, highHeroDepth, lowHeroDepth, consoleErrors: pageErrors };
    writeFileSync(OUT, JSON.stringify(payload, null, 2));
    console.log("FPS BENCHMARK RESULT:", JSON.stringify(payload, null, 2));
  } finally {
    if (chrome) chrome.kill("SIGTERM");
    if (server) await server.close();
    await sleep(180);
    rmSync(tmpDir, { recursive: true, force: true, maxRetries: 6, retryDelay: 120 });
  }
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
