// Fast deterministic capture harness for SUDO hero-render iterations:
// Captures the live 3D close stage (room picker, shop, full-stage hero shot), close bust, and match-camera fight stills
// (full 1600x900, 16:9 tight match fight crop around SUDO, and closer 13m camera).
//
// Usage:
//   HERO_OUT=tmp/remote-out/baseline npx tsx packages/client/scripts/captureSudoHero.ts
//   HERO_BUILD=0 HERO_OUT=... npx tsx packages/client/scripts/captureSudoHero.ts
import type { ChildProcess } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { createDrone, getEntity, grantCredits, submitCommand } from "@cyberlane/sim";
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
const OUT = process.env.HERO_OUT ?? join(repo, "tmp", "remote-out", "hero-cap");
const DIST = process.env.HERO_DIST ?? join(repo, "tmp", "hero-dist");
const REBUILD = process.env.HERO_BUILD !== "0";
const SKIP_MATCH = process.env.HERO_SKIP_MATCH === "1";
const CAP_EXPRS = process.env.HERO_EXPRS === "1";
const W = 1600;
const H = 900;
const ANGLE = process.env.HERO_ANGLE ?? "gl";

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
let activeRoomCode = "";
const hook = (room: { code?: string }, match: StageMatch): void => {
  if (activeRoomCode && room?.code && room.code !== activeRoomCode) return;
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
    const t = setTimeout(() => reject(new Error(`stage timeout (${what})`)), 12000);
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

async function shotPng(tab: Tab, path: string, clip?: { x: number; y: number; width: number; height: number; scale?: number }): Promise<void> {
  const params: Record<string, unknown> = { format: "png" };
  if (clip) params.clip = { x: clip.x, y: clip.y, width: clip.width, height: clip.height, scale: clip.scale ?? 1 };
  const res = await tab.send<{ data: string }>("Page.captureScreenshot", params);
  writeFileSync(path, Buffer.from(res.data, "base64"));
}

async function main(): Promise<void> {
  mkdirSync(OUT, { recursive: true });
  if (REBUILD || !existsSync(join(DIST, "index.html"))) {
    console.log("Building client...");
    await build({
      root: clientDir,
      base: "./",
      logLevel: "warn",
      build: { outDir: DIST, emptyOutDir: true },
    });
  }

  const tmpDir = mkdtempSync(join(tmpdir(), "sudo-hero-cap-"));
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  const pageErrors: string[] = [];

  try {
    const contentDir = join(tmpDir, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    server = await startServer({
      port: 0,
      speed: 1,
      staticDir: DIST,
      logDir: join(tmpDir, "logs"),
      log: () => {},
      contentDir,
      hooks: { boundary: hook },
    });

    const gpuArgs = ANGLE === "swiftshader"
      ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
      : ANGLE === "vulkan"
        ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
        : ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"];

    const launched = await launchChrome(join(tmpDir, "profile"), `${W},${H}`, [
      "--hide-scrollbars",
      "--run-all-compositor-stages-before-draw",
      "--disable-gpu-compositing",
      "--autoplay-policy=no-user-gesture-required",
      ...gpuArgs,
    ]);
    chrome = launched.chrome;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    await tab.send("Page.addScriptToEvaluateOnNewDocument", {
      source: `
      const origGetCtx = HTMLCanvasElement.prototype.getContext;
      HTMLCanvasElement.prototype.getContext = function(kind, options) {
        return origGetCtx.call(this, kind, kind.startsWith("webgl")
          ? { ...options, preserveDrawingBuffer: true } : options);
      };
    `,
    });
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
    tab.on((method, params) => {
      if (method === "Runtime.exceptionThrown") pageErrors.push(JSON.stringify(params).slice(0, 400));
      else if (method === "Runtime.consoleAPICalled" && params.type === "error") {
        const args = (params.args as { value?: string; description?: string }[] | undefined) ?? [];
        pageErrors.push(args.map((a) => a.value ?? a.description ?? "").join(" ").slice(0, 400));
      }
    });

    // Navigate with stage3d=1 and quality=high so the live 3D close stage renders in room & shop.
    await tab.send("Page.navigate", { url: `${server.httpUrl}?capture=0&stage3d=1&quality=high&mute=1` });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby", 30000);

    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = 'SUDO'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 15000);
    activeRoomCode = await tab.eval<string>("window.__cyber.room?.code ?? ''");
    await tab.eval(`document.querySelector('.figure-tile[data-figure="sudo"]')?.click()`);
    await tab.waitFor(`document.querySelector('.figure-scene')?.dataset.stageMode === '3d'`, "room 3d stage", 30000);
    await sleep(600);

    // 1. Hero-select room still + tight crop of the 3D stage card
    await shotPng(tab, join(OUT, "room_sudo_3d.png"));
    const roomRect = await tab.eval<{ x: number; y: number; width: number; height: number } | null>(`(() => {
      const el = document.querySelector('.figure-scene');
      if (!el) return null;
      const r = el.getBoundingClientRect();
      return { x: Math.round(r.x), y: Math.round(r.y), width: Math.round(r.width), height: Math.round(r.height) };
    })()`);
    if (roomRect && roomRect.width > 10) {
      await shotPng(tab, join(OUT, "stage_room_crop.png"), roomRect);
    }
    console.log("Captured room_sudo_3d.png + stage_room_crop.png");

    // 2. Start match and wait for all figures
    const g = "window.__cyber.game()";
    await tab.eval("document.querySelector('.lobby-start')?.click()");
    await tab.waitFor(`window.__cyber.inGame && ${g}`, "match start", 30000);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === 'sudo' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "all figures ready", 45000);
    await sleep(300);

    // 3. Open shop (live 3D stage inside shop)
    await tab.eval(`window.dispatchEvent(new KeyboardEvent('keydown', { key: 'p', code: 'KeyP', bubbles: true }))`);
    await tab.waitFor(`document.querySelector('.character-stage')?.dataset.stageMode === '3d'`, "shop 3d stage", 25000);
    await sleep(700);
    await shotPng(tab, join(OUT, "shop_sudo_3d.png"));
    const shopRect = await tab.eval<{ x: number; y: number; width: number; height: number } | null>(`(() => {
      const el = document.querySelector('.character-stage');
      if (!el) return null;
      const r = el.getBoundingClientRect();
      return { x: Math.round(r.x), y: Math.round(r.y), width: Math.round(r.width), height: Math.round(r.height) };
    })()`);
    if (shopRect && shopRect.width > 10) {
      await shotPng(tab, join(OUT, "stage_shop_crop.png"), shopRect);
    }
    console.log("Captured shop_sudo_3d.png + stage_shop_crop.png");

    // Capture true borderless full-res 3:4 portrait showcase + bust close-up + rear-3/4 turn + signature gesture peak!
    await tab.eval(`(() => {
      const st = document.querySelector('.character-stage');
      if (!st) return;
      window.__stageParent = st.parentElement;
      window.__stageNext = st.nextSibling;
      st.dataset.prevStyle = st.getAttribute('style') || '';
      window.__hiddenHud = [];
      for (const el of Array.from(document.body.children)) {
        if (el !== st && el instanceof HTMLElement) {
          window.__hiddenHud.push([el, el.style.visibility]);
          el.style.visibility = 'hidden';
        }
      }
      document.body.appendChild(st);
      st.style.cssText = 'position:fixed;left:0;top:0;width:675px;height:900px;z-index:2147483647;overflow:hidden;border:none;border-radius:0;margin:0;padding:0;background:#0a0e18;mask-image:none;-webkit-mask-image:none;';
      for (const ch of Array.from(st.children)) {
        if (!ch.classList.contains('stage-3d-canvas') && !ch.classList.contains('stage-deck')) {
          ch.dataset.prevDisp = ch.style.display;
          ch.style.display = 'none';
        }
      }
    })()`);
    await sleep(340);
    await tab.eval(`document.querySelector('.character-stage')?.__stageControl?.setYaw(0, true)`);
    await sleep(160);
    await shotPng(tab, join(OUT, "stage_hero_3x4.png"), { x: 0, y: 0, width: 675, height: 900 });

    // Close bust shot matching splash image crop (full cat-ear headset, bangs, eyes, fang, hoodie, 3-card lanyard, skirt waistband!)
    await tab.eval(`(() => {
      const c = document.querySelector('.character-stage')?.__stageControl;
      if (!c) return;
      c.setZoom(0.56);
      c.setCameraOffsetY(0.42);
      c.setYaw(0.03, true);
      c.setExpression?.('grin');
    })()`);
    await sleep(180);
    await shotPng(tab, join(OUT, "stage_bust_close.png"), { x: 0, y: 0, width: 675, height: 760 });

    if (CAP_EXPRS) {
      for (const expr of ["grin", "neutral", "effort", "blink", "hit", "happy"]) {
        await tab.eval(`document.querySelector('.character-stage')?.__stageControl?.setExpression?.('${expr}')`);
        await sleep(100);
        await shotPng(tab, join(OUT, `stage_expr_${expr}.png`), { x: 0, y: 0, width: 675, height: 760 });
      }
      await tab.eval(`(() => {
        const c = document.querySelector('.character-stage')?.__stageControl;
        c?.setExpression?.('grin');
        c?.setEyeLook?.(0.014, 0.0);
      })()`);
      await sleep(100);
      await shotPng(tab, join(OUT, "stage_eyelook_left.png"), { x: 0, y: 0, width: 675, height: 760 });
      await tab.eval(`(() => {
        const c = document.querySelector('.character-stage')?.__stageControl;
        c?.setExpression?.(null);
        c?.setEyeLook?.(0, 0);
      })()`);
    } else {
      await tab.eval(`document.querySelector('.character-stage')?.__stageControl?.setExpression?.(null)`);
    }

    // Signature gesture peak (headset tap + happy fang grin + magenta HDR pulse!)
    await tab.eval(`(() => {
      const c = document.querySelector('.character-stage')?.__stageControl;
      if (!c) return;
      c.setZoom(1.0);
      c.setCameraOffsetY(0.0);
      c.setYaw(0.0, true);
      c.triggerGesture(false);
    })()`);
    await sleep(960);
    await shotPng(tab, join(OUT, "stage_gesture_peak.png"), { x: 0, y: 0, width: 675, height: 900 });

    // 3/4 rear turntable shot
    await tab.eval(`(() => {
      const c = document.querySelector('.character-stage')?.__stageControl;
      if (!c) return;
      c.setYaw(2.35, true);
    })()`);
    await sleep(200);
    await shotPng(tab, join(OUT, "stage_turn_back3q.png"), { x: 0, y: 0, width: 675, height: 900 });

    // Restore stage element cleanly back inside shop modal before closing shop
    await tab.eval(`(() => {
      const st = document.querySelector('.character-stage');
      if (!st) return;
      st.setAttribute('style', st.dataset.prevStyle || '');
      for (const ch of Array.from(st.children)) {
        if (ch.dataset && 'prevDisp' in ch.dataset) ch.style.display = ch.dataset.prevDisp;
      }
      if (window.__stageParent) {
        window.__stageParent.insertBefore(st, window.__stageNext || null);
      }
      for (const [el, prev] of (window.__hiddenHud || [])) {
        el.style.visibility = prev;
      }
    })()`);
    await sleep(100);
    console.log("Captured stage_hero_3x4.png + stage_bust_close.png + stage_gesture_peak.png + stage_turn_back3q.png");

    if (SKIP_MATCH) {
      writeFileSync(join(OUT, "meta.json"), JSON.stringify({ roomRect, shopRect, pageErrors, skipMatch: true }, null, 2));
      if (pageErrors.length > 0) console.warn("Page errors:", pageErrors);
      return;
    }

    // Close shop cleanly via its close button
    await tab.eval(`document.querySelector('.shop-close')?.click()`);
    await tab.waitFor(`!document.querySelector('.shop-backdrop.open, .shop-modal.open') && getComputedStyle(document.querySelector('.shop-close')).visibility !== 'visible' || !document.querySelector('.shop-close')?.offsetParent`, "shop closed", 5000).catch(() => {});
    await sleep(300);

    // 4. Stage a rich District open-lane fight with SUDO, opposing operatives, and drone waves
    const info = await tab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] }>(
      `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`,
    );
    const enemySeats = info.roster.filter((r) => r.team !== info.team).map((r) => r.seat);
    const allySeats = info.roster.filter((r) => r.team === info.team && r.seat !== info.seat).map((r) => r.seat);
    const side = (x: number): number => (info.team === "A" ? x : 240 - x);
    const fwd = info.team === "A" ? 1 : -1;
    const spot = { x: side(114), y: 28.7 };

    await stage("stage fight", (m) => {
      const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
      for (const s of [...enemySeats, ...allySeats]) {
        if (controllers) controllers[s] = null;
      }
      grantCredits(m.world, info.seat, 8000, "passive");
      const me = getEntity(m.world, m.world.players[info.seat].entityId)!;
      me.hp = me.maxHp = 2500;
      put(me, spot.x - fwd * 2.1, spot.y + 0.3);

      const e0 = getEntity(m.world, m.world.players[enemySeats[0]].entityId)!;
      e0.hp = e0.maxHp = 2500;
      // Place primary opponent slightly forward-south so SUDO faces ~3/4 toward camera mid-fight (matching key image!)
      put(e0, spot.x + fwd * 2.8, spot.y + 1.9);

      if (enemySeats[1] !== undefined) {
        const e1 = getEntity(m.world, m.world.players[enemySeats[1]].entityId)!;
        e1.hp = e1.maxHp = 2500;
        put(e1, spot.x + fwd * 5.0, spot.y + 2.4);
      }
      if (allySeats[0] !== undefined) {
        const a0 = getEntity(m.world, m.world.players[allySeats[0]].entityId)!;
        a0.hp = a0.maxHp = 2500;
        put(a0, spot.x - fwd * 4.8, spot.y - 2.2);
      }

      const myTeamNum: 0 | 1 = me.team === 1 ? 1 : 0;
      const foeTeamNum: 0 | 1 = myTeamNum === 0 ? 1 : 0;
      for (let i = 0; i < 3; i++) {
        createDrone(m.ctx, m.world, myTeamNum, 0, i < 2 ? "melee" : "ranged", spot.x - fwd * (0.4 + i * 0.9), spot.y + 2.3 + (i - 1) * 0.65);
        createDrone(m.ctx, m.world, foeTeamNum, 0, i < 2 ? "melee" : "ranged", spot.x + fwd * (1.2 + i * 0.9), spot.y + 1.9 + (i - 1) * 0.65);
      }
      // Order SUDO and primary enemy to trade basic attacks so SUDO is actively fighting
      submitCommand(m.ctx, m.world, info.seat, { type: "attack", targetId: e0.id });
      submitCommand(m.ctx, m.world, enemySeats[0], { type: "attack", targetId: me.id });
    });

    // Wait for combat placement to settle, then trigger fresh attack right before capture so SUDO is mid-whip!
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 0.8}, ${spot.y + 0.6}, 24, false)`);
    await sleep(220);

    const foeId = await tab.eval<number>(`${g}.assetDebug().figures.find(f => f.seat === ${enemySeats[0]})?.id ?? -1`);
    if (foeId >= 0) {
      await tab.eval(`${g}.foreignCommand({ type: "attack", targetId: ${foeId} }, "script")`);
    }
    await sleep(145);

    await shotPng(tab, join(OUT, "match_fight_1600.png"));

    // Compute SUDO's screen position and capture a tight 800x450 (16:9) match fight crop centered on SUDO + immediate fight
    const mePos = await tab.eval<{ sx: number; sy: number } | null>(
      `${g}.assetDebug().figures.find(f => f.seat === ${info.seat}) ?? null`,
    );
    const cropW = 800;
    const cropH = 450;
    const cx = mePos ? Math.round(mePos.sx + 100 * fwd) : W / 2;
    const cy = mePos ? Math.round(mePos.sy - 15) : H / 2;
    const rx = Math.max(0, Math.min(W - cropW, Math.round(cx - cropW / 2)));
    const ry = Math.max(0, Math.min(H - cropH, Math.round(cy - cropH / 2)));
    await shotPng(tab, join(OUT, "match_fight_crop.png"), { x: rx, y: ry, width: cropW, height: cropH });
    console.log("Captured match_fight_1600.png + match_fight_crop.png", { mePos, rx, ry });

    // 5. Closer match camera (dist = 13m) centered on SUDO to verify close-zoom holding up
    await tab.eval(`${g}.debugCamera(${spot.x - fwd * 1.4}, ${spot.y + 0.3}, 13, false)`);
    await sleep(250);
    await shotPng(tab, join(OUT, "match_close_13m.png"));
    console.log("Captured match_close_13m.png");

    writeFileSync(join(OUT, "meta.json"), JSON.stringify({ mePos, rx, ry, roomRect, shopRect, pageErrors }, null, 2));
    if (pageErrors.length > 0) console.warn("Page errors:", pageErrors);
  } finally {
    if (chrome) chrome.kill("SIGTERM");
    if (server) await server.close();
    rmSync(tmpDir, { recursive: true, force: true });
  }
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
