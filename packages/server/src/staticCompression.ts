// Shared by the production build and the Vite asset middleware. Node's codecs, no extra dependency.
import { extname } from "node:path";
import { brotliCompressSync, constants, gzipSync } from "node:zlib";

const COMPRESSIBLE = new Set([".html", ".js", ".mjs", ".css", ".json", ".map", ".svg", ".txt", ".wasm", ".gltf", ".glb", ".bin", ".bmp", ".tga", ".hdr"]);

export function compressionCandidate(file: string, bytes: Uint8Array): boolean {
  if (bytes.length < 1024 || bytes.length > 256 * 1024 * 1024 || !COMPRESSIBLE.has(extname(file).toLowerCase())) return false;
  if (extname(file).toLowerCase() !== ".glb") return true;
  try {
    const data = Buffer.from(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    if (data.readUInt32LE(0) !== 0x46546c67 || data.readUInt32LE(4) !== 2 || data.readUInt32LE(8) !== data.length || data.readUInt32LE(16) !== 0x4e4f534a) return false;
    const json = JSON.parse(data.toString("utf8", 20, 20 + data.readUInt32LE(12))) as { extensionsUsed?: string[]; extensionsRequired?: string[] };
    // Conservatively skip mixed compressed/uncompressed models too. Embedded PNGs alone do not
    // imply compressed geometry: ordinary character GLBs still benefit substantially.
    return ![...(json.extensionsUsed ?? []), ...(json.extensionsRequired ?? [])].some((s) => /^(EXT_meshopt_compression|KHR_meshopt_compression|KHR_draco_mesh_compression)$/.test(s));
  } catch { return false; }
}

/** Keep only useful sidecars (at least 5% and 128 bytes saved). */
export function compressedCopies(file: string, bytes: Uint8Array): Partial<Record<"br" | "gz", Buffer>> {
  if (!compressionCandidate(file, bytes)) return {};
  const copies = {
    br: brotliCompressSync(bytes, { params: { [constants.BROTLI_PARAM_QUALITY]: 6 } }),
    gz: gzipSync(bytes, { level: 9 }),
  };
  return Object.fromEntries(Object.entries(copies).filter(([, data]) => data.length <= bytes.length * 0.95 && data.length <= bytes.length - 128));
}
