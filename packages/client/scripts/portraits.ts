// Vite plugin: the portraits of the figure picker, cut from each Operative's texture atlas in art/ when they are
// asked for, so that the repository keeps one copy of every image. The right half of
// art/models/operatives/<id>/<id>_base.png is the redrawn face as a front view (docs/pipeline/operatives.md); a
// square around it is scaled down to a small PNG. The dev server answers /portraits/<id>.png from memory; the build
// writes dist/portraits/<id>.png. No image library: a minimal PNG reader (8-bit RGB or RGBA, not interlaced) and
// writer on node:zlib.
import { existsSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { deflateSync, inflateSync } from "node:zlib";
import type { Plugin } from "vite";

/** Size of a portrait in pixels, and where the face sits in the atlas's head half (fractions of its height). */
const SIZE = 168;
const CROP = { cx: 0.5, cy: 0.42, size: 0.76 };

interface Rgb {
  width: number;
  height: number;
  /** 3 bytes per pixel. */
  data: Uint8Array;
}

function readPng(buf: Buffer): Rgb {
  if (buf.readUInt32BE(0) !== 0x89504e47) throw new Error("not a PNG");
  let off = 8;
  let width = 0;
  let height = 0;
  let channels = 0;
  const idat: Buffer[] = [];
  while (off < buf.length) {
    const len = buf.readUInt32BE(off);
    const type = buf.toString("latin1", off + 4, off + 8);
    const body = buf.subarray(off + 8, off + 8 + len);
    if (type === "IHDR") {
      width = body.readUInt32BE(0);
      height = body.readUInt32BE(4);
      const depth = body[8];
      const colour = body[9];
      if (depth !== 8 || body[12] !== 0 || (colour !== 2 && colour !== 6)) throw new Error("only 8-bit RGB(A) PNGs without interlacing");
      channels = colour === 2 ? 3 : 4;
    } else if (type === "IDAT") {
      idat.push(body);
    } else if (type === "IEND") {
      break;
    }
    off += 12 + len;
  }
  const raw = inflateSync(Buffer.concat(idat));
  const stride = width * channels;
  const out = new Uint8Array(width * height * 3);
  const prev = new Uint8Array(stride);
  const cur = new Uint8Array(stride);
  for (let y = 0; y < height; y++) {
    const f = raw[y * (stride + 1)];
    const row = raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1));
    for (let i = 0; i < stride; i++) {
      const a = i >= channels ? cur[i - channels] : 0;
      const b = prev[i];
      const c = i >= channels ? prev[i - channels] : 0;
      let v = row[i];
      if (f === 1) v += a;
      else if (f === 2) v += b;
      else if (f === 3) v += (a + b) >> 1;
      else if (f === 4) {
        const p = a + b - c;
        const pa = Math.abs(p - a);
        const pb = Math.abs(p - b);
        const pc = Math.abs(p - c);
        v += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
      }
      cur[i] = v & 255;
    }
    for (let x = 0; x < width; x++) {
      out[(y * width + x) * 3] = cur[x * channels];
      out[(y * width + x) * 3 + 1] = cur[x * channels + 1];
      out[(y * width + x) * 3 + 2] = cur[x * channels + 2];
    }
    prev.set(cur);
  }
  return { width, height, data: out };
}

const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    t[n] = c >>> 0;
  }
  return t;
})();

function crc32(bufs: Buffer[]): number {
  let c = 0xffffffff;
  for (const b of bufs) for (let i = 0; i < b.length; i++) c = CRC_TABLE[(c ^ b[i]) & 255] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

function chunk(type: string, body: Buffer): Buffer {
  const head = Buffer.alloc(8);
  head.writeUInt32BE(body.length, 0);
  head.write(type, 4, "latin1");
  const crc = Buffer.alloc(4);
  crc.writeUInt32BE(crc32([head.subarray(4), body]), 0);
  return Buffer.concat([head, body, crc]);
}

function writePng(img: Rgb): Buffer {
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(img.width, 0);
  ihdr.writeUInt32BE(img.height, 4);
  ihdr[8] = 8;
  ihdr[9] = 2;
  const stride = img.width * 3;
  const raw = Buffer.alloc((stride + 1) * img.height);
  for (let y = 0; y < img.height; y++) {
    // Filter "Sub" on every row: flat toon colours compress well with it.
    raw[y * (stride + 1)] = 1;
    for (let i = 0; i < stride; i++) {
      const v = img.data[y * stride + i];
      const a = i >= 3 ? img.data[y * stride + i - 3] : 0;
      raw[y * (stride + 1) + 1 + i] = (v - a) & 255;
    }
  }
  return Buffer.concat([Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]), chunk("IHDR", ihdr), chunk("IDAT", deflateSync(raw, { level: 9 })), chunk("IEND", Buffer.alloc(0))]);
}

/** The face square of an atlas, averaged down to SIZE x SIZE. */
export function portraitFromAtlas(atlas: Buffer): Buffer {
  const src = readPng(atlas);
  const s = src.height;
  const x0 = src.width / 2 + (CROP.cx - CROP.size / 2) * s;
  const y0 = (CROP.cy - CROP.size / 2) * s;
  const step = (CROP.size * s) / SIZE;
  const out = new Uint8Array(SIZE * SIZE * 3);
  for (let y = 0; y < SIZE; y++) {
    for (let x = 0; x < SIZE; x++) {
      let r = 0;
      let g = 0;
      let b = 0;
      let n = 0;
      const sx0 = Math.floor(x0 + x * step);
      const sy0 = Math.floor(y0 + y * step);
      const sx1 = Math.max(sx0 + 1, Math.floor(x0 + (x + 1) * step));
      const sy1 = Math.max(sy0 + 1, Math.floor(y0 + (y + 1) * step));
      for (let sy = Math.max(0, sy0); sy < Math.min(src.height, sy1); sy++) {
        for (let sx = Math.max(0, sx0); sx < Math.min(src.width, sx1); sx++) {
          const o = (sy * src.width + sx) * 3;
          r += src.data[o];
          g += src.data[o + 1];
          b += src.data[o + 2];
          n++;
        }
      }
      const o = (y * SIZE + x) * 3;
      out[o] = n ? Math.round(r / n) : 0;
      out[o + 1] = n ? Math.round(g / n) : 0;
      out[o + 2] = n ? Math.round(b / n) : 0;
    }
  }
  return writePng({ width: SIZE, height: SIZE, data: out });
}

export function portraitsPlugin(repo: string, figures: readonly string[]): Plugin {
  const cache = new Map<string, Buffer | null>();
  const get = (id: string): Buffer | null => {
    if (!cache.has(id)) {
      // Since the look pass: the rendered bust of the figure's model (packages/client/portraits/<id>.png, written by
      // scripts/renderPortraits.ts and kept in the repository). The cut from the atlas stays as the fallback for a
      // figure without a rendering.
      const rendered = join(repo, "packages", "client", "portraits", `${id}.png`);
      if (existsSync(rendered)) {
        cache.set(id, readFileSync(rendered));
        return cache.get(id) ?? null;
      }
      try {
        cache.set(id, portraitFromAtlas(readFileSync(join(repo, "art", "models", "operatives", id, `${id}_base.png`))));
      } catch (err) {
        console.warn(`portrait of ${id} unavailable: ${err instanceof Error ? err.message : String(err)}`);
        cache.set(id, null);
      }
    }
    return cache.get(id) ?? null;
  };
  return {
    name: "cyberlane-portraits",
    configureServer(server) {
      server.middlewares.use((req, res, next) => {
        const m = /^\/portraits\/([a-z]+)\.png$/.exec((req.url ?? "").split("?")[0]);
        const png = m && figures.includes(m[1]) ? get(m[1]) : null;
        if (!png) return next();
        res.setHeader("content-type", "image/png");
        res.setHeader("cache-control", "no-cache");
        res.end(png);
      });
    },
    generateBundle() {
      for (const id of figures) {
        const png = get(id);
        if (png) this.emitFile({ type: "asset", fileName: `portraits/${id}.png`, source: png });
      }
    },
  };
}
