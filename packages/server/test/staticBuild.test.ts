import assert from "node:assert/strict";
import { test } from "node:test";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync, existsSync } from "node:fs";
import { join, resolve } from "node:path";
import { brotliDecompressSync, gunzipSync } from "node:zlib";
import { compressedCopies, compressionCandidate } from "../src/staticCompression.ts";
import { compressTree } from "../../client/scripts/delivery.ts";

function glb(extensionsUsed: string[] = []): Buffer {
  const text = Buffer.from(JSON.stringify({ asset: { version: "2.0" }, extensionsUsed }));
  const json = Buffer.alloc((text.length + 3) & ~3, 0x20); json.set(text);
  const header = Buffer.alloc(20); header.writeUInt32LE(0x46546c67); header.writeUInt32LE(2, 4); header.writeUInt32LE(28 + json.length + 4096, 8); header.writeUInt32LE(json.length, 12); header.writeUInt32LE(0x4e4f534a, 16);
  const bin = Buffer.alloc(4104); bin.writeUInt32LE(4096); bin.writeUInt32LE(0x004e4942, 4);
  return Buffer.concat([header, json, bin]);
}
test("shared compression policy: GLB inspection, precompressed formats, minimum savings and round-trip", () => {
  for (const ext of ["js", "css", "json", "wasm", "svg", "bin", "hdr", "bmp"]) {
    const source = Buffer.from("repeated payload ".repeat(2048));
    const copies = compressedCopies("asset." + ext, source);
    assert.deepEqual(brotliDecompressSync(copies.br!), source); assert.deepEqual(gunzipSync(copies.gz!), source);
  }
  assert.ok(compressedCopies("character.glb", glb()).br);
  for (const extension of ["EXT_meshopt_compression", "KHR_meshopt_compression", "KHR_draco_mesh_compression"]) assert.deepEqual(compressedCopies("compressed.glb", glb([extension])), {});
  for (const ext of ["ogg", "mp3", "png", "jpg", "jpeg", "webp", "avif", "ktx2", "woff2", "gz", "br"]) assert.deepEqual(compressedCopies("asset." + ext, Buffer.alloc(8192)), {});
  assert.deepEqual(compressedCopies("small.js", Buffer.alloc(100)), {});
  assert.equal(compressionCandidate("broken.glb", Buffer.alloc(8192)), false);
  // Deterministic pseudorandom data: no meaningful transport saving.
  let state = 12345;
  const noise = Buffer.alloc(8192); for (let i = 0; i < noise.length; i++) { state ^= state << 13; state ^= state >>> 17; state ^= state << 5; noise[i] = state & 255; }
  assert.deepEqual(compressedCopies("random.wasm", noise), {});
});

test("build tree writes negotiated sidecars once, keeps world GLB URLs ordinary and removes stale copies", () => {
  const parent = resolve("tmp/static"); mkdirSync(parent, { recursive: true });
  const root = mkdtempSync(join(parent, "build-test-"));
  try {
    mkdirSync(join(root, "assets"));
    const file = join(root, "assets", "world-Ab12_cdE.glb");
    const source = glb(); writeFileSync(file, source);
    writeFileSync(join(root, "song.ogg"), Buffer.alloc(8192));
    writeFileSync(join(root, "song.ogg.gz"), "stale");
    compressTree(root);
    assert.deepEqual(readFileSync(file), source);
    assert.deepEqual(gunzipSync(readFileSync(file + ".gz")), source);
    assert.deepEqual(brotliDecompressSync(readFileSync(file + ".br")), source);
    assert.equal(existsSync(file + ".gz.br"), false);
    assert.equal(existsSync(join(root, "song.ogg.gz")), false);
    writeFileSync(file, glb(["EXT_meshopt_compression"])); compressTree(root);
    assert.equal(existsSync(file + ".gz"), false); assert.equal(existsSync(file + ".br"), false);
  } finally { rmSync(root, { recursive: true, force: true }); }
});
