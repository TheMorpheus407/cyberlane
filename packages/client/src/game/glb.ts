// Fetching a GLB: through the copies the browser keeps (assetCache.ts), so that a second start loads from disk. Built
// copies of the world are gzip files (scripts/gzAssets.ts), unpacked here with the browser's DecompressionStream; the
// dev server sends the file itself. Bytes on the wire, bytes from the store and the time it took are kept for the
// smoke run's loading report.
import type { GLTF } from "three/examples/jsm/loaders/GLTFLoader.js";
import { GLTFLoader } from "three/examples/jsm/loaders/GLTFLoader.js";
import { fetchKept } from "./assetCache.ts";
import { countKept } from "./loading/downloads.ts";
import { startLoad } from "./loading/inFlight.ts";

export interface GlbStats {
  files: number;
  bytesOnWire: number;
  /** Bytes taken from the browser's store instead of the network. */
  bytesKept: number;
  bytesUnpacked: number;
  failed: string[];
  /** Milliseconds from the first request to the last file parsed. */
  firstAt: number;
  lastAt: number;
}

export const glbStats: GlbStats = { files: 0, bytesOnWire: 0, bytesKept: 0, bytesUnpacked: 0, failed: [], firstAt: 0, lastAt: 0 };

const loader = new GLTFLoader();

/** Anisotropic samples for every texture of a world model. The match camera looks down at 52 degrees, so walls and
 * roofs are seen at a slant; with one sample their mipmaps blur them. The renderer clamps it to what the adapter has. */
let worldAnisotropy = 8;
export function setWorldAnisotropy(samples: number): void {
  worldAnisotropy = samples;
}

function sharpen(gltf: GLTF): void {
  gltf.scene.traverse(object => {
    const material = (object as { material?: unknown }).material;
    for (const one of Array.isArray(material) ? material : [material]) {
      if (!one || typeof one !== "object") continue;
      for (const value of Object.values(one)) {
        if (value && typeof value === "object" && (value as { isTexture?: boolean }).isTexture) {
          (value as { anisotropy: number }).anisotropy = worldAnisotropy;
        }
      }
    }
  });
}

async function modelBytes(url: string): Promise<ArrayBuffer> {
  const { bytes, kept } = await fetchKept(url);
  if (kept) {
    glbStats.bytesKept += bytes.byteLength;
    countKept(bytes.byteLength);
  } else {
    glbStats.bytesOnWire += bytes.byteLength;
  }
  if (!url.endsWith(".gz")) return bytes;
  if (typeof DecompressionStream === "undefined") throw new Error("this browser cannot unpack gzip");
  return new Response(new Blob([bytes]).stream().pipeThrough(new DecompressionStream("gzip"))).arrayBuffer();
}

/** A GLB as it is, through the kept copies (the figures prepare their textures themselves, figures.ts). */
export async function fetchGltf(url: string): Promise<GLTF> {
  const done = startLoad();
  try {
    return await loader.parseAsync(await modelBytes(url), "");
  } finally {
    done();
  }
}

export async function loadGlb(url: string, name: string): Promise<GLTF> {
  if (glbStats.firstAt === 0) glbStats.firstAt = performance.now();
  const done = startLoad();
  try {
    const buf = await modelBytes(url);
    glbStats.bytesUnpacked += buf.byteLength;
    const gltf = await loader.parseAsync(buf, "");
    sharpen(gltf);
    glbStats.files++;
    glbStats.lastAt = performance.now();
    return gltf;
  } catch (err) {
    glbStats.failed.push(name);
    throw err;
  } finally {
    done();
  }
}
