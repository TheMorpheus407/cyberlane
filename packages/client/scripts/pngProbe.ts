// Mean colour of a region of a PNG screenshot, without an image library: capture scripts use it to notice a frame
// the browser delivered black or with swapped colour channels (seen on a GPU under load) and take it again.
import { inflateSync } from "node:zlib";

export interface Rgb {
  r: number;
  g: number;
  b: number;
}

function paeth(a: number, b: number, c: number): number {
  const p = a + b - c;
  const pa = Math.abs(p - a);
  const pb = Math.abs(p - b);
  const pc = Math.abs(p - c);
  return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

/** Mean colour of the rectangle given as fractions of the image (8-bit RGB or RGBA, not interlaced). */
export function meanColor(png: Buffer, x0: number, y0: number, x1: number, y1: number): Rgb {
  const width = png.readUInt32BE(16);
  const height = png.readUInt32BE(20);
  const channels = png[25] === 6 ? 4 : 3;
  if (png[24] !== 8 || (png[25] !== 2 && png[25] !== 6) || png[28] !== 0) throw new Error("unsupported PNG layout");
  const parts: Buffer[] = [];
  for (let at = 8; at < png.length; ) {
    const length = png.readUInt32BE(at);
    if (png.toString("latin1", at + 4, at + 8) === "IDAT") parts.push(png.subarray(at + 8, at + 8 + length));
    at += 12 + length;
  }
  const raw = inflateSync(Buffer.concat(parts));
  const stride = width * channels;
  const rows = new Uint8Array(height * stride);
  for (let y = 0; y < height; y++) {
    const filter = raw[y * (stride + 1)];
    const src = y * (stride + 1) + 1;
    const dst = y * stride;
    for (let i = 0; i < stride; i++) {
      const left = i >= channels ? rows[dst + i - channels] : 0;
      const up = y > 0 ? rows[dst + i - stride] : 0;
      const upLeft = y > 0 && i >= channels ? rows[dst + i - stride - channels] : 0;
      const predicted = filter === 1 ? left : filter === 2 ? up : filter === 3 ? (left + up) >> 1 : filter === 4 ? paeth(left, up, upLeft) : 0;
      rows[dst + i] = (raw[src + i] + predicted) & 255;
    }
  }
  const sum = [0, 0, 0];
  let count = 0;
  for (let y = Math.floor(y0 * height); y < Math.ceil(y1 * height); y++) {
    for (let x = Math.floor(x0 * width); x < Math.ceil(x1 * width); x++) {
      for (let k = 0; k < 3; k++) sum[k] += rows[y * stride + x * channels + k];
      count++;
    }
  }
  const n = Math.max(1, count);
  return { r: sum[0] / n, g: sum[1] / n, b: sum[2] / n };
}

/** Whether a frame of the night lane came back black or with red and blue swapped. */
export function spoiledLaneFrame(png: Buffer): boolean {
  const c = meanColor(png, 0, 0.4, 0.12, 0.7);
  return c.r + c.g + c.b < 30 || c.r > c.b;
}
