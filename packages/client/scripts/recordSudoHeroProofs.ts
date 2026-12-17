// Records final proof videos WITH real synchronized game sound on the build machine (using AudioWorklet tap):
//   1. `sudo_stage_showcase.mp4` — live 3D close stage: idle with secondary motion, voice preview +
//      signature gesture ("helpdesk ping"), smooth 360° turntable turn, and close-up bust hold.
//   2. `sudo_match_fight.mp4` — active District lane fight at standard match camera (24 m, 55-80 px)
//      with real combat sound, basic attacks & abilities, followed by closer-camera fight (13 m).
//
// Usage:
//   HERO_OUT=tmp/remote-out/proofs npx tsx packages/client/scripts/recordSudoHeroProofs.ts
import type { ChildProcess } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { commitBuild, createDrone, getEntity, grantCredits, submitCommand } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";
import { AUDIO_TAP_SCRIPT, SceneRecorder } from "./soundCapture.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const OUT = process.env.HERO_OUT ?? join(repo, "tmp", "remote-out", "proofs");
const DIST = process.env.HERO_DIST ?? join(repo, "tmp", "hero-dist");
const REBUILD = process.env.HERO_BUILD === "1";
const W = 1280;
const H = 720;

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
    const t = setTimeout(() => reject(new Error(`proof stage timeout (${what})`)), 12000);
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

const WITH_STAGE = process.env.HERO_STAGE === "1";

async function main(): Promise<void> {
  mkdirSync(OUT, { recursive: true });
  if (REBUILD || !existsSync(join(DIST, "index.html"))) {
    await build({
      root: clientDir,
      base: "./",
      logLevel: "warn",
      build: { outDir: DIST, emptyOutDir: true },
    });
  }

  const tmpDir = mkdtempSync(join(tmpdir(), "sudo-hero-proofs-"));
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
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

    const angle = process.env.HERO_ANGLE ?? "vulkan";
    const gpuArgs = angle === "swiftshader"
      ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
      : angle === "gl"
        ? ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"]
        : ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"];
    const launched = await launchChrome(join(tmpDir, "profile"), `${W},${H}`, [
      "--hide-scrollbars",
      "--mute-audio",
      "--autoplay-policy=no-user-gesture-required",
      ...gpuArgs,
    ]);
    chrome = launched.chrome;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: AUDIO_TAP_SCRIPT });
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });

    const rec = new SceneRecorder(tab, join(tmpDir, "rec"), OUT, W, H, { width: 1600, height: 900, fps: 30 });
    mkdirSync(join(tmpDir, "rec"), { recursive: true });

    // -------------------------------------------------------------------------
    // SCENE 1: Close 3D Stage Showcase (idle + signature gesture + voice + 360° turn)
    // The 3D stage is off by default; the film asks for it.
    // -------------------------------------------------------------------------
    const baseUrl = `${server.httpUrl}?capture=0&world=1&figures=1&quality=high${WITH_STAGE ? "&stage3d=1" : ""}`;
    await tab.send("Page.navigate", { url: baseUrl });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby load", 30000);
    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = 'SUDO'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room ready", 20000);
    await tab.eval(`document.querySelector('.figure-tile[data-figure="sudo"]')?.click()`);
    // The close stage is recorded only on request: her figure is judged in the match.
    if (WITH_STAGE) {
      await tab.waitFor(`document.querySelector('.figure-scene')?.dataset.stageMode === '3d'`, "room 3d hero stage", 25000);
      // Warm up the stage AudioContext + AudioWorklet tap before recording begins so both
      // the signature chime and HTMLAudioElement voice preview capture cleanly without drift.
      await tab.eval(`document.querySelector('.figure-scene')?.__stageControl?.triggerGesture(true)`);
      await sleep(900);
      await tab.eval(`document.querySelector('.figure-scene')?.__stageControl?.setYaw(0, true)`);
      await sleep(1600);

      // The films show the stage itself, large: the room's stage is lifted out of the lobby layout for their length.
      await tab.eval(`(() => {
        const st = document.querySelector('.figure-scene');
        if (!st) return;
        window.__stageParent = st.parentElement;
        window.__stageNext = st.nextSibling;
        window.__stageStyle = st.getAttribute('style') || '';
        window.__stageHidden = [];
        for (const el of Array.from(document.body.children)) {
          if (el !== st && el instanceof HTMLElement) {
            window.__stageHidden.push([el, el.style.visibility]);
            el.style.visibility = 'hidden';
          }
        }
        document.body.appendChild(st);
        document.body.style.background = '#0a0e18';
        st.style.cssText = 'position:fixed;left:0;top:0;width:1600px;height:900px;z-index:2147483647;overflow:hidden;border:none;border-radius:0;margin:0;padding:0;background:#0a0e18;mask-image:none;-webkit-mask-image:none;';
      })()`);
      await sleep(700);
      await rec.begin("sudo_turntable");
      await tab.eval(`new Promise((resolve) => {
        const c = document.querySelector('.figure-scene')?.__stageControl;
        if (!c) { resolve(); return; }
        const dur = 12000;
        const t0 = performance.now();
        function step(now) {
          const p = Math.min(1, (now - t0) / dur);
          c.setYaw(p * Math.PI * 2, true);
          if (p < 1) requestAnimationFrame(step);
          else resolve();
        }
        requestAnimationFrame(step);
      })`);
      const turnRes = await rec.finish("sudo_turntable", "SUDO turntable", "One full turn of the camera round her stage idle");
      console.log("Recorded sudo_turntable:", turnRes.mp4);
      await tab.eval(`document.querySelector('.figure-scene')?.__stageControl?.setYaw(0, true)`);
      await sleep(500);

      await rec.begin("sudo_stage_showcase");
      // 1a. Stage idle (5 s), then her authored turn (3.6 s)
      await sleep(5000);
      await tab.eval(`document.querySelector('.figure-scene')?.__stageControl?.playShot('stage_turn')`);
      await sleep(3800);
      // 1b. Click SUDO's "Preview voice" button + trigger her signature headset-tap gesture with sound!
      await tab.eval(`(() => {
        const btn = Array.from(document.querySelectorAll('button')).find(b => /preview voice/i.test(b.textContent || ''));
        btn?.click();
        document.querySelector('.figure-scene')?.__stageControl?.triggerGesture(true);
      })()`);
      await sleep(2400);

      // 1c. Smooth in-page 360° turntable orbit right on the live room 3D stage (4.8s)
      await tab.eval(`new Promise((resolve) => {
        const c = document.querySelector('.figure-scene')?.__stageControl;
        if (!c) { resolve(); return; }
        const dur = 4800;
        const t0 = performance.now();
        function step(now) {
          const p = Math.min(1, (now - t0) / dur);
          const eased = p < 0.5 ? 2 * p * p : 1 - Math.pow(-2 * p + 2, 2) / 2;
          c.setYaw(eased * Math.PI * 2, true);
          if (p < 1) requestAnimationFrame(step);
          else resolve();
        }
        requestAnimationFrame(step);
      })`);
      // 1d. Smooth zoom into close-up bust + second playful gesture beat (2.6s)
      await tab.eval(`new Promise((resolve) => {
        const c = document.querySelector('.figure-scene')?.__stageControl;
        if (!c) { resolve(); return; }
        c.setYaw(0.05, true);
        const dur = 550;
        const t0 = performance.now();
        function step(now) {
          const p = Math.min(1, (now - t0) / dur);
          const e = 1 - Math.pow(1 - p, 3);
          c.setZoom(1.0 - 0.38 * e);
          c.setCameraOffsetY(0.32 * e);
          if (p < 1) requestAnimationFrame(step);
          else { c.triggerGesture(true); resolve(); }
        }
        requestAnimationFrame(step);
      })`);
      await sleep(2200);
      const stageRes = await rec.finish("sudo_stage_showcase", "SUDO Close 3D Stage Showcase", "Idle, voice + signature gesture, 360 turntable, close bust");
      console.log("Recorded sudo_stage_showcase:", stageRes.mp4, stageRes.loudness);

      // Reset zoom and put the stage back into the lobby before starting the match
      await tab.eval(`(() => {
        const st = document.querySelector('.figure-scene');
        const c = st?.__stageControl;
        c?.setZoom(1.0);
        c?.setCameraOffsetY(0.0);
        if (st && window.__stageParent) {
          st.setAttribute('style', window.__stageStyle);
          window.__stageParent.insertBefore(st, window.__stageNext);
          for (const [el, vis] of window.__stageHidden) el.style.visibility = vis;
        }
      })()`);
      await sleep(300);

    }

    // -------------------------------------------------------------------------
    // SCENE 2: Match fight (24 m standard match camera -> 19 m, the closest zoom) with real combat audio
    // -------------------------------------------------------------------------
    const g = "window.__cyber.game()";
    await tab.eval("document.querySelector('.lobby-start')?.click()");
    await tab.waitFor(`window.__cyber.inGame && ${g}`, "match start", 30000);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === 'sudo' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "figures ready", 45000);
    await sleep(400);

    interface RosterEntry { seat: number; team: "A" | "B"; figure: string }
    const info = await tab.eval<{ seat: number; team: "A" | "B"; roster: RosterEntry[] }>(
      `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`,
    );
    const enemySeats = info.roster.filter((r) => r.team !== info.team).map((r) => r.seat);
    const allySeats = info.roster.filter((r) => r.team === info.team && r.seat !== info.seat).map((r) => r.seat);
    const side = (x: number): number => (info.team === "A" ? x : 240 - x);
    const fwd = info.team === "A" ? 1 : -1;
    const spot = { x: side(114), y: 28.7 };

    const catalogue = JSON.parse(readFileSync(join(repo, "content", "catalogue.json"), "utf8")) as { programs: { id: string; def: unknown }[] };
    const progOf = (id: string) => catalogue.programs.find((x) => x.id === id)!.def;

    await stage("fight setup", (m) => {
      const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
      for (const s of [...enemySeats, ...allySeats]) {
        if (controllers) controllers[s] = null;
      }
      grantCredits(m.world, info.seat, 80000, "passive");
      // Her kit by cast shape: line, cone, point, self, dash, target (slots 0 to 5).
      const kit = ["needle", "sweep", "ripple", "pulse", "stride", "contact"].map((id) => progOf(id) as never);
      const built = commitBuild(m.ctx, m.world, info.seat, { augments: { compute: 12 }, programs: kit });
      if (!built.ok) throw new Error(`commitBuild failed: ${built.reason}`);
      const me = getEntity(m.world, m.world.players[info.seat].entityId)!;
      me.hp = me.maxHp = 5000;
      put(me, spot.x - fwd * 2.0, spot.y + 0.2);

      const e0 = getEntity(m.world, m.world.players[enemySeats[0]].entityId)!;
      e0.hp = e0.maxHp = 5000;
      put(e0, spot.x + fwd * 2.8, spot.y + 1.6);

      if (enemySeats[1] !== undefined) {
        const e1 = getEntity(m.world, m.world.players[enemySeats[1]].entityId)!;
        e1.hp = e1.maxHp = 5000;
        put(e1, spot.x + fwd * 4.6, spot.y - 0.9);
      }
      if (allySeats[0] !== undefined) {
        const a0 = getEntity(m.world, m.world.players[allySeats[0]].entityId)!;
        a0.hp = a0.maxHp = 5000;
        put(a0, spot.x - fwd * 4.4, spot.y - 1.8);
      }
      const myTeamNum: 0 | 1 = me.team === 1 ? 1 : 0;
      const foeTeamNum: 0 | 1 = myTeamNum === 0 ? 1 : 0;
      for (let i = 0; i < 3; i++) {
        createDrone(m.ctx, m.world, myTeamNum, 0, i < 2 ? "melee" : "ranged", spot.x - fwd * (0.4 + i * 0.9), spot.y + 2.4 + (i - 1) * 0.6);
        createDrone(m.ctx, m.world, foeTeamNum, 0, i < 2 ? "melee" : "ranged", spot.x + fwd * (1.2 + i * 0.9), spot.y + 2.0 + (i - 1) * 0.6);
      }
      submitCommand(m.ctx, m.world, enemySeats[0], { type: "attack", targetId: me.id });
    });

    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 0.6}, ${spot.y + 0.5}, 24, false)`);
    await sleep(300);

    const foeId = await tab.eval<number>(`${g}.assetDebug().figures.find(f => f.seat === ${enemySeats[0]})?.id ?? -1`);

    await rec.begin("sudo_match_fight");
    // 2a. Standard match camera (24 m) active fighting with basic attacks + Q + W (~6.5 s)
    if (foeId >= 0) {
      await tab.eval(`${g}.foreignCommand({ type: "attack", targetId: ${foeId} }, "script")`);
    }
    await sleep(1600);
    await tab.eval(`${g}.foreignCommand({ type: "cast", slot: 0, x: ${spot.x + fwd * 2.8}, y: ${spot.y + 1.6} }, "script")`);
    await sleep(1400);
    await tab.eval(`${g}.foreignCommand({ type: "move", x: ${spot.x - fwd * 0.6}, y: ${spot.y - 0.4} }, "script")`);
    await sleep(1100);
    if (foeId >= 0) {
      await tab.eval(`${g}.foreignCommand({ type: "attack", targetId: ${foeId} }, "script")`);
    }
    await sleep(1500);

    // 2b. To the closest zoom the game allows (24 m -> 19 m) while she keeps fighting, then the rest of her kit,
    // basic attacks between the casts.
    for (let i = 1; i <= 22; i++) {
      const dist = 24 - 5 * (i / 22);
      await tab.eval(`${g}.debugCamera(${(spot.x - fwd * 0.2).toFixed(2)}, ${(spot.y + 0.2).toFixed(2)}, ${dist.toFixed(2)}, false)`);
      await sleep(45);
    }
    const attack = async (hold: number): Promise<void> => {
      if (foeId >= 0) await tab.eval(`${g}.foreignCommand({ type: "attack", targetId: ${foeId} }, "script")`);
      await sleep(hold);
    };
    const cast = async (slot: number, dx: number, dy: number, hold: number): Promise<void> => {
      await tab.eval(`${g}.foreignCommand({ type: "cast", slot: ${slot}, x: ${spot.x} + ${fwd * dx}, y: ${spot.y} + ${dy} }, "script")`);
      await sleep(hold);
    };
    await cast(1, 2.6, 1.4, 1500);
    await attack(1600);
    await cast(2, 2.4, 1.2, 1600);
    await attack(1400);
    await cast(3, 0, 0, 1800);
    await cast(4, 1.8, -1.2, 1300);
    await attack(1400);
    await cast(5, 2.8, 1.6, 1500);
    await attack(2000);

    const matchRes = await rec.finish("sudo_match_fight", "SUDO match fight (24 m, then 19 m)", "District lane: basic attacks and her six Programs (line, cone, point, self, dash, target)");
    console.log("Recorded sudo_match_fight:", matchRes.mp4, matchRes.loudness);

    writeFileSync(join(OUT, "proofs_meta.json"), JSON.stringify({ match: matchRes }, null, 2));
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
