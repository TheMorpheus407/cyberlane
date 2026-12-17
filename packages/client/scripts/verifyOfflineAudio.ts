// Deterministic OfflineAudioContext proof: renders the exact compound announcer chain
// (gate_down_own -> lane_top -> core_exposed_own + first_wave) through Chromium's non-realtime OfflineAudioContext
// to prove whether stutters originate in the audio assets/graph or in the capture tap.
import type { ChildProcess } from "node:child_process";
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import { startServer } from "@cyberlane/server";
import { launchChrome, Tab } from "./cdp.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const outDir = resolve(process.env.OFFLINE_OUT ?? join(repo, "tmp", "captures", "offline_proof"));
const DIST = process.env.SOUND_DIST ?? join(repo, "tmp", "sound-dist");
const VOICE = process.env.OFFLINE_VOICE ?? "robot_system";

async function run(): Promise<void> {
  mkdirSync(outDir, { recursive: true });
  const tmpDir = mkdtempSync(join(tmpdir(), "cyberlane-offline-"));
  let chrome: ChildProcess | null = null;
  let server: Awaited<ReturnType<typeof startServer>> | null = null;
  try {
    if (process.env.SOUND_BUILD !== "0") {
      await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
    }
    server = await startServer({ port: 0, speed: 1, staticDir: DIST, logDir: join(tmpDir, "logs"), log: () => {} });
    const launched = await launchChrome(join(tmpDir, "profile"), "800,600", ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]);
    chrome = launched.chrome;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.navigate", { url: `${server.httpUrl}?capture=0&announcer=${VOICE}` });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open'", "lobby", 20000);

    const res = await tab.eval<{ sr: number; dur: number; b64: string; maxBlockCorr: number; files: string[] }>(`(async () => {
      const urls = window.__cyber.audio ? null : null;
      const bank = window.__cyber.audio.bank;
      const seq = ['first_wave', 'gate_down_own', 'lane_top', 'core_exposed_own', 'victory'];
      const voice = ${JSON.stringify(VOICE)};
      const rawBufs = [];
      const sr = 48000;
      const probe = new OfflineAudioContext(2, 128, sr);
      for (const f of seq) {
        const key = 'ann:' + voice + '/' + f;
        const url = bank.urls[key];
        if (!url) throw new Error('missing url for ' + key);
        const ab = await (await fetch(url)).arrayBuffer();
        const dec = await probe.decodeAudioData(ab);
        rawBufs.push({ file: f, buf: dec });
      }
      const gaps = [0.45, 0.10, 0.30, 0.45, 0.25];
      let total = 0.2;
      for (let i = 0; i < rawBufs.length; i++) total += rawBufs[i].buf.duration + gaps[i];
      const off = new OfflineAudioContext(2, Math.ceil(total * sr), sr);
      let t = 0.2;
      for (let i = 0; i < rawBufs.length; i++) {
        const s = off.createBufferSource();
        s.buffer = rawBufs[i].buf;
        s.connect(off.destination);
        s.start(t);
        t += rawBufs[i].buf.duration + gaps[i];
      }
      const rendered = await off.startRendering();
      const ch0 = rendered.getChannelData(0);
      const ch1 = rendered.getChannelData(1);
      // Check adjacent 4096-sample blocks for exact ScriptProcessor-style stutter repeats (corr > 0.995 on non-silent blocks).
      let maxCorr = 0;
      const blk = 4096;
      for (let i = 0; i + blk * 2 <= ch0.length; i += blk) {
        let e1 = 0, e2 = 0, dot = 0;
        for (let j = 0; j < blk; j++) {
          const a = ch0[i + j], b = ch0[i + blk + j];
          e1 += a * a; e2 += b * b; dot += a * b;
        }
        if (e1 > 1e-4 && e2 > 1e-4) {
          const c = dot / Math.sqrt(e1 * e2);
          if (c > maxCorr) maxCorr = c;
        }
      }
      const inter = new Float32Array(ch0.length * 2);
      for (let i = 0; i < ch0.length; i++) { inter[i * 2] = ch0[i]; inter[i * 2 + 1] = ch1[i]; }
      const bytes = new Uint8Array(inter.buffer);
      let bin = '';
      for (let i = 0; i < bytes.length; i += 0x8000) bin += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
      return { sr, dur: rendered.duration, b64: btoa(bin), maxBlockCorr: Math.round(maxCorr * 10000) / 10000, files: seq };
    })()`);

    const f32 = join(tmpDir, "offline.f32");
    const ogg = join(outDir, `offline_${VOICE}.ogg`);
    writeFileSync(f32, Buffer.from(res.b64, "base64"));
    const enc = spawnSync("ffmpeg", ["-y", "-loglevel", "error", "-f", "f32le", "-ar", String(res.sr), "-ac", "2", "-i", f32, "-c:a", "libvorbis", "-q:a", "6", ogg], { encoding: "utf8" });
    if (enc.status !== 0) throw new Error(enc.stderr);
    console.log(`OFFLINE OK (${VOICE}): dur=${res.dur.toFixed(2)}s | max4096BlockCorr=${res.maxBlockCorr} | file=${ogg}`);
  } finally {
    await server?.close().catch(() => {});
    if (chrome?.pid) {
      try {
        process.kill(-chrome.pid, "SIGKILL");
      } catch {
        // gone
      }
    }
    rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
  }
}

run().catch((e) => {
  console.error(e);
  process.exit(1);
});
