// Headless Web Audio PCM tap (AudioWorklet on the dedicated real-time audio rendering thread), synchronized
// screencast recorder, loudness metering and reel stitching. Captures the page's real AudioContext output directly
// before ctx.destination while outputting digital silence (combined with --mute-audio so nothing sounds aloud).
import { spawnSync } from "node:child_process";
import { appendFileSync, existsSync, mkdirSync, unlinkSync, writeFileSync } from "node:fs";
import { join, relative, resolve } from "node:path";
import type { Tab } from "./cdp.ts";

export interface LoudnessMetrics {
  durationSec: number;
  sampleRate: number;
  integratedLufs: number | null;
  lraLu: number | null;
  maxMomentaryLufs: number | null;
  maxShortTermLufs: number | null;
  truePeakDbtp: number | null;
  samplePeak: number;
  clippedSamples: number;
  captureMode?: "audioworklet" | "scriptprocessor";
  audioDriftMs?: number;
}

export interface SceneResult {
  id: string;
  label: string;
  mp4: string;
  ogg: string;
  frames: number;
  loudness: LoudnessMetrics;
  audioReport: unknown;
  notes?: string;
}

/**
 * Injected via Page.addScriptToEvaluateOnNewDocument before any game script runs.
 * Intercepts connections to AudioContext.destination and routes them into an AudioWorkletNode running on
 * Chromium's dedicated real-time audio rendering thread (immune to main-thread GLB/rendering/screencast stalls).
 * Transfers 4096-frame float32 blocks zero-copy to the page and drains in chunks ONLY after recording ends.
 */
export const AUDIO_TAP_SCRIPT = `(() => {
  const WORKLET_CODE = \`
    class CyberlaneTapProcessor extends AudioWorkletProcessor {
      constructor() {
        super();
        this.active = false;
        this.bufFrames = 4096;
        this.buf = new Float32Array(this.bufFrames * 2);
        this.pos = 0;
        this.peak = 0;
        this.clipped = 0;
        this.totalFrames = 0;
        this.port.onmessage = (e) => {
          const m = e.data;
          if (!m) return;
          if (m.cmd === 'begin') {
            this.pos = 0;
            this.peak = 0;
            this.clipped = 0;
            this.totalFrames = 0;
            this.active = true;
            this.port.postMessage({ type: 'started', currentTime: currentTime });
          } else if (m.cmd === 'end') {
            this.flush();
            this.active = false;
            this.port.postMessage({
              type: 'ended',
              totalFrames: this.totalFrames,
              peak: this.peak,
              clipped: this.clipped,
              currentTime: currentTime,
            });
          }
        };
      }
      flush() {
        if (this.pos <= 0) return;
        const out = this.buf.slice(0, this.pos * 2);
        this.pos = 0;
        this.port.postMessage(
          { type: 'pcm', buf: out.buffer, peak: this.peak, clipped: this.clipped, totalFrames: this.totalFrames },
          [out.buffer]
        );
      }
      process(inputs) {
        if (!this.active) return true;
        const inp = inputs[0];
        const ch0 = inp && inp[0];
        const ch1 = (inp && inp[1]) || ch0;
        const n = ch0 ? ch0.length : 128;
        let pk = this.peak;
        let cl = this.clipped;
        for (let i = 0; i < n; i++) {
          const l = ch0 ? ch0[i] : 0;
          const r = ch1 ? ch1[i] : 0;
          const al = l < 0 ? -l : l;
          const ar = r < 0 ? -r : r;
          if (al > pk) pk = al;
          if (ar > pk) pk = ar;
          if (al >= 0.999) cl++;
          if (ar >= 0.999) cl++;
          const idx = this.pos * 2;
          this.buf[idx] = l;
          this.buf[idx + 1] = r;
          this.pos++;
          this.totalFrames++;
          if (this.pos >= this.bufFrames) {
            this.peak = pk;
            this.clipped = cl;
            this.flush();
          }
        }
        this.peak = pk;
        this.clipped = cl;
        return true;
      }
    }
    registerProcessor('cyberlane-tap', CyberlaneTapProcessor);
  \`;

  const taps = new WeakMap();
  const tapList = [];
  const attachedMedia = new WeakSet();
  let lastCtx = null;
  let workletUrl = null;
  const state = {
    active: false,
    mode: 'audioworklet',
    sampleRate: 48000,
    chunks: [],
    totalFrames: 0,
    samplePeak: 0,
    clipped: 0,
    wallStartMs: 0,
    audioStartTime: 0,
    audioEndTime: 0,
  };

  function getWorkletUrl() {
    if (!workletUrl) {
      workletUrl = URL.createObjectURL(new Blob([WORKLET_CODE], { type: 'application/javascript' }));
    }
    return workletUrl;
  }

  const origConnect = AudioNode.prototype.connect;
  const origMediaSrc = AudioContext.prototype.createMediaElementSource;
  AudioContext.prototype.createMediaElementSource = function(el) {
    attachedMedia.add(el);
    lastCtx = this;
    return origMediaSrc.call(this, el);
  };
  const origPlay = HTMLMediaElement.prototype.play;
  HTMLMediaElement.prototype.play = function(...args) {
    if (lastCtx && !attachedMedia.has(this)) {
      try {
        attachedMedia.add(this);
        const src = origMediaSrc.call(lastCtx, this);
        const tap = getTap(lastCtx);
        origConnect.call(src, tap.input);
      } catch {
        // leave unattached if already bound
      }
    }
    return origPlay.apply(this, args);
  };

  function getTap(ctx) {
    lastCtx = ctx;
    let tap = taps.get(ctx);
    if (tap) return tap;
    state.sampleRate = ctx.sampleRate || 48000;
    const input = ctx.createGain();
    input.gain.value = 1;

    const silent = ctx.createGain();
    silent.gain.value = 0;
    origConnect.call(silent, ctx.destination);

    tap = {
      ctx,
      input,
      silent,
      node: null,
      mode: 'audioworklet',
      pendingStart: null,
      pendingEnd: null,
      ready: null,
      chunks: [],
    };

    const installFallback = () => {
      tap.mode = 'scriptprocessor';
      state.mode = 'scriptprocessor';
      const proc = ctx.createScriptProcessor(512, 2, 2);
      proc.onaudioprocess = (ev) => {
        if (!state.active) return;
        const inBuf = ev.inputBuffer;
        const len = inBuf.length;
        const ch0 = inBuf.getChannelData(0);
        const ch1 = inBuf.numberOfChannels > 1 ? inBuf.getChannelData(1) : ch0;
        const out = new Float32Array(len * 2);
        let pk = state.samplePeak;
        let cl = state.clipped;
        for (let i = 0; i < len; i++) {
          const l = ch0[i];
          const r = ch1[i];
          const al = Math.abs(l);
          const ar = Math.abs(r);
          if (al > pk) pk = al;
          if (ar > pk) pk = ar;
          if (al >= 0.999) cl++;
          if (ar >= 0.999) cl++;
          out[i * 2] = l;
          out[i * 2 + 1] = r;
        }
        state.samplePeak = pk;
        state.clipped = cl;
        state.totalFrames += len;
        tap.chunks.push(out.buffer);
      };
      origConnect.call(input, proc);
      origConnect.call(proc, silent);
      tap.node = proc;
    };

    if (ctx.audioWorklet && typeof AudioWorkletNode === 'function') {
      tap.ready = ctx.audioWorklet
        .addModule(getWorkletUrl())
        .then(() => {
          const node = new AudioWorkletNode(ctx, 'cyberlane-tap', {
            numberOfInputs: 1,
            numberOfOutputs: 1,
            outputChannelCount: [2],
          });
          node.port.onmessage = (ev) => {
            const m = ev.data;
            if (!m) return;
            if (m.type === 'pcm') {
              tap.chunks.push(m.buf);
              if (m.peak > state.samplePeak) state.samplePeak = m.peak;
              state.clipped = Math.max(state.clipped, m.clipped);
              state.totalFrames = Math.max(state.totalFrames, m.totalFrames);
            } else if (m.type === 'started') {
              state.audioStartTime = m.currentTime;
              if (tap.pendingStart) {
                const fn = tap.pendingStart;
                tap.pendingStart = null;
                fn(m);
              }
            } else if (m.type === 'ended') {
              state.audioEndTime = m.currentTime;
              if (m.peak > state.samplePeak) state.samplePeak = m.peak;
              state.clipped = Math.max(state.clipped, m.clipped);
              state.totalFrames = Math.max(state.totalFrames, m.totalFrames);
              if (tap.pendingEnd) {
                const fn = tap.pendingEnd;
                tap.pendingEnd = null;
                fn(m);
              }
            }
          };
          origConnect.call(input, node);
          origConnect.call(node, silent);
          tap.node = node;
          if (state.active) node.port.postMessage({ cmd: 'begin' });
        })
        .catch(() => {
          installFallback();
        });
    } else {
      installFallback();
      tap.ready = Promise.resolve();
    }

    taps.set(ctx, tap);
    tapList.push(tap);
    return tap;
  }

  AudioNode.prototype.connect = function(dest, ...rest) {
    if (dest && this.context && dest === this.context.destination) {
      const tap = getTap(this.context);
      origConnect.call(this, tap.input, ...rest);
      return dest;
    }
    return origConnect.call(this, dest, ...rest);
  };

  function buffersToBase64(bufs) {
    let totalBytes = 0;
    for (const b of bufs) totalBytes += b.byteLength;
    if (totalBytes === 0) return '';
    const merged = new Uint8Array(totalBytes);
    let off = 0;
    for (const b of bufs) {
      merged.set(new Uint8Array(b), off);
      off += b.byteLength;
    }
    let bin = '';
    const step = 0x8000;
    for (let i = 0; i < merged.length; i += step) {
      bin += String.fromCharCode(...merged.subarray(i, i + step));
    }
    return btoa(bin);
  }

  // The page may run several audio contexts (the stage has its own beside the game's). Each tap records its own
  // stream from the same start; the streams are summed sample by sample into one, never appended to each other.
  function mixTaps() {
    const streams = [];
    for (const t of tapList) {
      let total = 0;
      for (const b of t.chunks) total += b.byteLength / 4;
      const pcm = new Float32Array(total);
      let off = 0;
      for (const b of t.chunks) {
        pcm.set(new Float32Array(b), off);
        off += b.byteLength / 4;
      }
      t.chunks = [];
      if (total > 0) streams.push(pcm);
    }
    if (streams.length === 0) return [];
    let longest = streams[0];
    for (const s of streams) if (s.length > longest.length) longest = s;
    for (const s of streams) {
      if (s === longest) continue;
      for (let i = 0; i < s.length; i++) longest[i] += s[i];
    }
    const out = [];
    const slice = 131072;
    for (let i = 0; i < longest.length; i += slice) out.push(longest.slice(i, i + slice).buffer);
    return out;
  }

  window.__soundCap = {
    async begin() {
      await Promise.all(tapList.map((t) => t.ready));
      state.chunks = [];
      for (const t of tapList) t.chunks = [];
      state.totalFrames = 0;
      state.samplePeak = 0;
      state.clipped = 0;
      state.wallStartMs = Date.now();
      state.audioStartTime = lastCtx ? lastCtx.currentTime : 0;
      state.audioEndTime = state.audioStartTime;
      state.active = true;
      await Promise.all(
        tapList.map((t) => {
          if (t.mode !== 'audioworklet' || !t.node) return Promise.resolve();
          return new Promise((resolve) => {
            const timer = setTimeout(resolve, 400);
            t.pendingStart = () => {
              clearTimeout(timer);
              resolve();
            };
            t.node.port.postMessage({ cmd: 'begin' });
          });
        })
      );
      return { sampleRate: state.sampleRate, wallStartMs: state.wallStartMs, mode: state.mode };
    },
    async end() {
      await Promise.all(
        tapList.map((t) => {
          if (t.mode !== 'audioworklet' || !t.node) return Promise.resolve();
          return new Promise((resolve) => {
            const timer = setTimeout(resolve, 600);
            t.pendingEnd = () => {
              clearTimeout(timer);
              resolve();
            };
            t.node.port.postMessage({ cmd: 'end' });
          });
        })
      );
      state.active = false;
      state.chunks = mixTaps();
      if (state.audioEndTime <= state.audioStartTime && lastCtx) {
        state.audioEndTime = lastCtx.currentTime;
      }
      const expectedSec = Math.max(0, state.audioEndTime - state.audioStartTime);
      const actualSec = state.totalFrames / (state.sampleRate || 48000);
      const driftMs = Math.round((actualSec - expectedSec) * 1000 * 10) / 10;
      return {
        sampleRate: state.sampleRate,
        totalFrames: state.totalFrames,
        samplePeak: state.samplePeak,
        clipped: state.clipped,
        mode: state.mode,
        remainingChunks: state.chunks.length,
        audioDriftMs: driftMs,
      };
    },
    pullChunk(maxBytes = 786432) {
      if (state.chunks.length === 0) return { b64: '', more: false };
      const batch = [];
      let bytes = 0;
      while (state.chunks.length > 0 && (bytes === 0 || bytes + state.chunks[0].byteLength <= maxBytes)) {
        const b = state.chunks.shift();
        batch.push(b);
        bytes += b.byteLength;
      }
      return { b64: buffersToBase64(batch), more: state.chunks.length > 0 };
    },
  };
})();`;

/** Measures EBU R128 / ITU-R BS.1770 loudness and true peak via ffmpeg. */
export function measureLoudness(
  audioPath: string,
  sampleRate: number,
  samplePeak: number,
  clippedSamples: number,
  captureMode?: "audioworklet" | "scriptprocessor",
  audioDriftMs?: number,
): LoudnessMetrics {
  const r = spawnSync(
    "ffmpeg",
    ["-hide_banner", "-nostats", "-loglevel", "verbose", "-i", audioPath, "-af", "ebur128=peak=true", "-f", "null", "-"],
    { encoding: "utf8", maxBuffer: 32 * 1024 * 1024 },
  );
  const stderr = r.stderr ?? "";
  let maxM = -120;
  let maxS = -120;
  let foundM = false;
  let foundS = false;
  for (const line of stderr.split("\n")) {
    if (!line.includes(" t:")) continue;
    const mm = /M:\s*(-?[\d.]+)/.exec(line);
    if (mm) {
      maxM = Math.max(maxM, Number(mm[1]));
      foundM = true;
    }
    const ms = /S:\s*(-?[\d.]+)/.exec(line);
    if (ms) {
      maxS = Math.max(maxS, Number(ms[1]));
      foundS = true;
    }
  }
  let integrated: number | null = null;
  let lra: number | null = null;
  let tp: number | null = null;
  const idx = stderr.lastIndexOf("Summary:");
  if (idx >= 0) {
    for (const raw of stderr.slice(idx).split("\n")) {
      const line = raw.trim();
      if (line.startsWith("I:")) integrated = Number(line.split(/\s+/)[1]);
      else if (line.startsWith("LRA:")) lra = Number(line.split(/\s+/)[1]);
      else if (line.startsWith("Peak:")) tp = Number(line.split(/\s+/)[1]);
    }
  }
  const durProbe = spawnSync("ffprobe", ["-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", audioPath], { encoding: "utf8" });
  const durationSec = Number(durProbe.stdout.trim()) || 0;
  return {
    durationSec: Number(durationSec.toFixed(2)),
    sampleRate,
    integratedLufs: integrated !== null && Number.isFinite(integrated) ? Number(integrated.toFixed(1)) : null,
    lraLu: lra !== null && Number.isFinite(lra) ? Number(lra.toFixed(1)) : null,
    maxMomentaryLufs: foundM ? Number(maxM.toFixed(1)) : null,
    maxShortTermLufs: foundS ? Number(maxS.toFixed(1)) : null,
    truePeakDbtp: tp !== null && Number.isFinite(tp) ? Number(tp.toFixed(1)) : null,
    samplePeak: Number(samplePeak.toFixed(4)),
    clippedSamples,
    ...(captureMode ? { captureMode } : {}),
    ...(audioDriftMs !== undefined ? { audioDriftMs } : {}),
  };
}

interface EndReply {
  sampleRate: number;
  totalFrames: number;
  samplePeak: number;
  clipped: number;
  mode: "audioworklet" | "scriptprocessor";
  remainingChunks: number;
  audioDriftMs: number;
}

export class SceneRecorder {
  private readonly tab: Tab;
  private readonly workDir: string;
  private readonly outDir: string;
  private readonly width: number;
  private readonly height: number;
  private readonly output: { width: number; height: number; fps: number };
  private active = false;
  private frames: { data: string; t: number }[] = [];
  private pcmPath = "";
  private wallStartSec = 0;

  private readonly native: boolean;

  constructor(
    tab: Tab,
    workDir: string,
    outDir: string,
    width: number,
    height: number,
    output: { width: number; height: number; fps: number } | boolean = { width: 1280, height: 720, fps: 24 },
  ) {
    this.native = output === true;
    this.output = typeof output === "boolean"
      ? (output ? { width, height, fps: 30 } : { width: 1280, height: 720, fps: 24 })
      : output;
    this.tab = tab;
    this.workDir = workDir;
    this.outDir = outDir;
    this.width = width;
    this.height = height;
    tab.on((method, params) => {
      if (!this.active || method !== "Page.screencastFrame") return;
      const meta = params.metadata as { timestamp?: number } | undefined;
      this.frames.push({ data: params.data as string, t: meta?.timestamp ?? Date.now() / 1000 });
      void tab.send("Page.screencastFrameAck", { sessionId: params.sessionId });
    });
  }

  get startMs(): number { return this.wallStartSec * 1000; }

  async begin(sceneId: string): Promise<void> {
    this.frames = [];
    this.pcmPath = join(this.workDir, `${sceneId}.f32`);
    if (existsSync(this.pcmPath)) unlinkSync(this.pcmPath);
    writeFileSync(this.pcmPath, Buffer.alloc(0));
    const started = await this.tab.eval<{ sampleRate: number; wallStartMs: number; mode: string }>("window.__soundCap.begin()");
    this.wallStartSec = started.wallStartMs / 1000;
    this.active = true;
    await this.tab.send("Page.startScreencast", {
      format: "jpeg",
      quality: this.native ? 92 : 82,
      maxWidth: this.width,
      maxHeight: this.height,
      everyNthFrame: 1,
    });
  }

  async finish(
    sceneId: string,
    label: string,
    notes?: string,
    limitSeconds?: number,
    slowOut?: { mp4: string; factor: number },
  ): Promise<SceneResult> {
    await this.tab.send("Page.stopScreencast");
    this.active = false;
    const final = await this.tab.eval<EndReply>("window.__soundCap.end()");
    let more = final.remainingChunks > 0;
    while (more) {
      const part = await this.tab.eval<{ b64: string; more: boolean }>("window.__soundCap.pullChunk()");
      if (part.b64) appendFileSync(this.pcmPath, Buffer.from(part.b64, "base64"));
      more = part.more;
    }
    const audioReport = await this.tab.eval<unknown>("window.__cyber?.audio?.report?.() ?? null");

    const sr = final.sampleRate || 48000;
    const wavPath = join(this.workDir, `${sceneId}.wav`);
    const oggPath = join(this.outDir, `${sceneId}.ogg`);
    const mp4Path = join(this.outDir, `${sceneId}.mp4`);

    // Convert raw interleaved float32 PCM to WAV for exact loudness measurement and muxing.
    const toWav = spawnSync("ffmpeg", [
      "-y", "-loglevel", "error", "-f", "f32le", "-ar", String(sr), "-ac", "2", "-i", this.pcmPath, "-c:a", "pcm_f32le", wavPath,
    ], { encoding: "utf8" });
    if (toWav.status !== 0) throw new Error(`wav encode failed for ${sceneId}: ${toWav.stderr}`);

    const loudness = measureLoudness(wavPath, sr, final.samplePeak, final.clipped, final.mode, final.audioDriftMs);

    // Apply a smooth 750 ms exponential (linear-dB) fade-out on standalone exports so rain beds & tails never cut abruptly.
    const fadeDur = Math.min(0.75, Math.max(0.15, loudness.durationSec * 0.12));
    const fadeStart = Math.max(0, loudness.durationSec - fadeDur);
    const fadeFilter = `afade=t=out:st=${fadeStart.toFixed(3)}:d=${fadeDur.toFixed(3)}:curve=exp`;

    const toOgg = spawnSync("ffmpeg", [
      "-y", "-loglevel", "error", "-i", wavPath, "-af", fadeFilter, "-c:a", "libvorbis", "-q:a", "5", oggPath,
    ], { encoding: "utf8" });
    if (toOgg.status !== 0) throw new Error(`ogg encode failed for ${sceneId}: ${toOgg.stderr}`);

    const frameDir = join(this.workDir, `frames_${sceneId}`);
    mkdirSync(frameDir, { recursive: true });
    if (this.frames.length === 0) {
      const snap = await this.tab.send<{ data: string }>("Page.captureScreenshot", { format: "jpeg", quality: 82 });
      this.frames.push({ data: snap.data, t: this.wallStartSec });
    }
    const list: string[] = [];
    const targetDur = Math.max(0.5, loudness.durationSec);
    let encodedFrames = 0;
    const fps = this.output.fps;
    this.frames.forEach((f, i) => {
      const next = this.frames[i + 1];
      const end = Math.round((next ? next.t - this.wallStartSec : targetDur) * fps);
      if (end <= encodedFrames) return;
      const file = join(frameDir, `f${String(i).padStart(5, "0")}.jpg`);
      writeFileSync(file, Buffer.from(f.data, "base64"));
      list.push(`file '${relative(frameDir, file)}'`);
      list.push(`option framerate ${this.native ? 1000 : fps}`);
      list.push(`duration ${((end - encodedFrames) / fps).toFixed(6)}`);
      encodedFrames = end;
    });
    list.push(list[list.length - 3], `option framerate ${this.native ? 1000 : fps}`);
    const listPath = join(frameDir, "list.txt");
    writeFileSync(listPath, `${list.join("\n")}\n`);

    const toMp4 = spawnSync("ffmpeg", [
      "-y", "-loglevel", "error",
      "-f", "concat", "-safe", "0", "-i", listPath,
      "-i", wavPath,
      "-map", "0:v:0", "-map", "1:a:0",
      "-vf", `fps=${this.output.fps},scale=${this.output.width}:${this.output.height}:force_original_aspect_ratio=decrease,pad=${this.output.width}:${this.output.height}:(ow-iw)/2:(oh-ih)/2,format=yuv420p`,
      "-c:v", "libx264", "-preset", "veryfast", "-crf", this.native ? "19" : "24",
      "-force_key_frames", "expr:gte(t,n_forced*2)", "-c:a", "aac", "-b:a", "128k",
      "-af", fadeFilter,
      ...(limitSeconds ? ["-t", String(limitSeconds)] : []), "-shortest", "-movflags", "+faststart",
      mp4Path,
    ], { encoding: "utf8" });
    if (toMp4.status !== 0) throw new Error(`mp4 mux failed for ${sceneId}: ${toMp4.stderr}`);

    if (slowOut) {
      const slowList: string[] = [];
      let elapsed = 0;
      const maxReal = limitSeconds ?? Infinity;
      // The normal-speed list above writes only the frames it shows; the slow film shows every captured frame.
      const last = this.frames.length - 1;
      writeFileSync(join(frameDir, `f${String(last).padStart(5, "0")}.jpg`), Buffer.from(this.frames[last].data, "base64"));
      this.frames.forEach((f, i) => {
        if (elapsed >= maxReal) return;
        const file = join(frameDir, `f${String(i).padStart(5, "0")}.jpg`);
        writeFileSync(file, Buffer.from(f.data, "base64"));
        const next = this.frames[i + 1];
        const rawDt = next ? Math.max(0.016, next.t - f.t) : 0.04;
        const dt = Number.isFinite(maxReal) ? Math.min(rawDt, Math.max(0.016, maxReal - elapsed)) : rawDt;
        elapsed += dt;
        slowList.push(`file '${relative(frameDir, file)}'`);
        slowList.push(`duration ${(dt * slowOut.factor).toFixed(4)}`);
      });
      slowList.push(`file 'f${String(this.frames.length - 1).padStart(5, "0")}.jpg'`);
      const slowListPath = join(frameDir, "list_slow.txt");
      writeFileSync(slowListPath, `${slowList.join("\n")}\n`);
      const toSlow = spawnSync("ffmpeg", [
        "-y", "-loglevel", "error",
        "-f", "concat", "-safe", "0", "-i", slowListPath,
        "-an",
        "-vf", `fps=${this.output.fps},scale=${this.output.width}:${this.output.height}:force_original_aspect_ratio=decrease,pad=${this.output.width}:${this.output.height}:(ow-iw)/2:(oh-ih)/2,format=yuv420p`,
        "-c:v", "libx264", "-preset", "veryfast", "-crf", "20",
        "-movflags", "+faststart",
        slowOut.mp4,
      ], { encoding: "utf8" });
      if (toSlow.status !== 0) throw new Error(`slow mp4 encode failed for ${sceneId}: ${toSlow.stderr}`);
    }

    return {
      id: sceneId,
      label,
      mp4: `${sceneId}.mp4`,
      ogg: `${sceneId}.ogg`,
      frames: this.frames.length,
      loudness,
      audioReport,
      notes,
    };
  }
}

export interface ReelSummary {
  mp4: string;
  ogg: string;
  loudness: LoudnessMetrics;
  chapters: { id: string; label: string; startSec: number; endSec: number }[];
}

/** Stitches all recorded scenes into one continuous reel (MP4 + OGG) with chapter timecodes. */
export function stitchReel(scenes: SceneResult[], workDir: string, outDir: string): ReelSummary {
  const absOut = resolve(outDir);
  const absWork = resolve(workDir);
  const mp4List = join(absWork, "reel_mp4.txt");
  const wavList = join(absWork, "reel_wav.txt");
  writeFileSync(mp4List, scenes.map((s) => `file '${join(absOut, s.mp4)}'`).join("\n") + "\n");
  writeFileSync(wavList, scenes.map((s) => `file '${join(absWork, `${s.id}.wav`)}'`).join("\n") + "\n");

  const reelWav = join(workDir, "reel.wav");
  const reelOgg = join(outDir, "reel.ogg");
  const reelMp4 = join(outDir, "reel.mp4");

  const catWav = spawnSync("ffmpeg", ["-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", wavList, "-c:a", "pcm_f32le", reelWav], { encoding: "utf8" });
  if (catWav.status !== 0) throw new Error(`reel wav concat failed: ${catWav.stderr}`);

  const peak = scenes.reduce((m, s) => Math.max(m, s.loudness.samplePeak), 0);
  const clipped = scenes.reduce((sum, s) => sum + s.loudness.clippedSamples, 0);
  const sr = scenes[0]?.loudness.sampleRate ?? 48000;
  const loudness = measureLoudness(reelWav, sr, peak, clipped);

  const toOgg = spawnSync("ffmpeg", ["-y", "-loglevel", "error", "-i", reelWav, "-c:a", "libvorbis", "-q:a", "5", reelOgg], { encoding: "utf8" });
  if (toOgg.status !== 0) throw new Error(`reel ogg failed: ${toOgg.stderr}`);

  const catMp4 = spawnSync("ffmpeg", [
    "-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", mp4List, "-c", "copy", "-movflags", "+faststart", reelMp4,
  ], { encoding: "utf8" });
  if (catMp4.status !== 0) throw new Error(`reel mp4 concat failed: ${catMp4.stderr}`);

  let cursor = 0;
  const chapters = scenes.map((s) => {
    const startSec = Number(cursor.toFixed(2));
    cursor += s.loudness.durationSec;
    return { id: s.id, label: s.label, startSec, endSec: Number(cursor.toFixed(2)) };
  });
  return { mp4: "reel.mp4", ogg: "reel.ogg", loudness, chapters };
}
