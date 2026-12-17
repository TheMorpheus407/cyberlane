// Lossless, in-memory experiment only. Never writes a converted model or changes art/.
// Uses the encoder already installed by this repo and the decoder bundled with its three.js.
// node packages/client/scripts/measure-meshopt.ts [art/models/operatives/hush/hush.glb]
import assert from "node:assert/strict";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { resolve } from "node:path";
import { brotliCompressSync, constants, gzipSync } from "node:zlib";
import { MeshoptEncoder } from "meshoptimizer/encoder";
import { MeshoptDecoder } from "three/examples/jsm/libs/meshopt_decoder.module.js";

const workspace = resolve(import.meta.dirname, "../../..");
const input = resolve(process.argv[2] ?? "art/models/operatives/hush/hush.glb");
if (!input.startsWith(resolve(workspace, "art/models/operatives") + "/")) throw new Error("choose a character GLB from this worktree");
const source = readFileSync(input);
assert.equal(source.readUInt32LE(0), 0x46546c67);
const jsonLength = source.readUInt32LE(12);
interface View { buffer: number; byteOffset?: number; byteLength: number; byteStride?: number; target?: number; extensions?: Record<string, unknown> }
interface Accessor { bufferView?: number; byteOffset?: number; count: number; componentType: number; type: string; sparse?: unknown }
const doc = JSON.parse(source.toString("utf8", 20, 20 + jsonLength)) as {
  buffers: { byteLength: number; extensions?: Record<string, unknown> }[];
  bufferViews: View[]; accessors: Accessor[]; extensionsUsed?: string[]; extensionsRequired?: string[];
};
assert.equal(doc.buffers.length, 1);
assert.ok(!doc.extensionsUsed?.some((x) => /meshopt|draco/.test(x)), "already compressed model");
const bin = source.subarray(28 + jsonLength);
await MeshoptEncoder.ready; await MeshoptDecoder.ready;
const pieces: Buffer[] = [];
let packedLength = 0;
let decodedLength = 0;
let encodedViews = 0;
let originalViewBytes = 0;
let encodedViewBytes = 0;
function append(bytes: Uint8Array): number {
  const off = packedLength;
  const aligned = Buffer.alloc((bytes.length + 3) & ~3); aligned.set(bytes);
  pieces.push(aligned); packedLength += aligned.length; return off;
}
const components: Record<string, number> = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4, MAT2: 4, MAT3: 9, MAT4: 16 };
const sizes: Record<number, number> = { 5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4 };
for (let index = 0; index < doc.bufferViews.length; index++) {
  const view = doc.bufferViews[index];
  const bytes = bin.subarray(view.byteOffset ?? 0, (view.byteOffset ?? 0) + view.byteLength);
  const accessors = doc.accessors.filter((a) => a.bufferView === index);
  const a = accessors[0];
  const stride = view.byteStride ?? (a ? components[a.type] * sizes[a.componentType] : 0);
  // Existing views in the measured model are homogeneous. Skip images, sparse and ambiguous layouts.
  const valid = a && accessors.every((b) => !b.sparse && (b.byteOffset ?? 0) === 0 && b.count === a.count && b.type === a.type && b.componentType === a.componentType)
    && stride > 0 && view.byteLength === a.count * stride;
  const mode = view.target === 34963 ? "INDICES" : "ATTRIBUTES";
  const encodable = valid && (mode === "INDICES" ? [2, 4].includes(stride) : stride % 4 === 0 && stride <= 256);
  if (encodable) {
    const encoded = MeshoptEncoder.encodeGltfBuffer(bytes, a.count, stride, mode, 0);
    const decoded = new Uint8Array(bytes.length);
    MeshoptDecoder.decodeGltfBuffer(decoded, a.count, stride, encoded, mode);
    assert.deepEqual(Buffer.from(decoded), bytes); // every encoded byte round-trips, including animation and skin data
    if (encoded.length < bytes.length) {
      const offset = append(encoded);
      view.buffer = 1; view.byteOffset = decodedLength; decodedLength += view.byteLength;
      view.extensions = { EXT_meshopt_compression: { buffer: 0, byteOffset: offset, byteLength: encoded.length, byteStride: stride, count: a.count, mode, filter: "NONE" } };
      encodedViews++; originalViewBytes += bytes.length; encodedViewBytes += encoded.length; continue;
    }
  }
  view.buffer = 0; view.byteOffset = append(bytes);
}
doc.extensionsUsed = [...(doc.extensionsUsed ?? []), "EXT_meshopt_compression"];
doc.extensionsRequired = [...(doc.extensionsRequired ?? []), "EXT_meshopt_compression"];
doc.buffers = [{ byteLength: packedLength }, { byteLength: decodedLength, extensions: { EXT_meshopt_compression: { fallback: true } } }];
const text = Buffer.from(JSON.stringify(doc));
const json = Buffer.alloc((text.length + 3) & ~3, 0x20); json.set(text);
const header = Buffer.alloc(20); header.writeUInt32LE(0x46546c67); header.writeUInt32LE(2, 4); header.writeUInt32LE(28 + json.length + packedLength, 8); header.writeUInt32LE(json.length, 12); header.writeUInt32LE(0x4e4f534a, 16);
const binaryHeader = Buffer.alloc(8); binaryHeader.writeUInt32LE(packedLength); binaryHeader.writeUInt32LE(0x004e4942, 4);
const experiment = Buffer.concat([header, json, binaryHeader, ...pieces]);
function measure(b: Buffer): { identity: number; gzip: number; brotli: number } {
  return { identity: b.length, gzip: gzipSync(b, { level: 9 }).length, brotli: brotliCompressSync(b, { params: { [constants.BROTLI_PARAM_QUALITY]: 6 } }).length };
}
const report = { input, method: "lossless EXT_meshopt_compression v0, no quantization/reordering/simplification, in memory only; all encoded bufferViews verified byte-for-byte using the decoder shipped with three.js", encodedViews, originalViewBytes, encodedViewBytes, original: measure(source), experiment: measure(experiment), note: "HTTP compression of meshopt is diagnostic only; delivery policy skips geometry-compressed GLBs. No visual test taken; exact decoded data preserves geometry/animation. Future adoption requires setMeshoptDecoder in the figure loader and an asset pipeline review." };
mkdirSync(resolve(workspace, "tmp/static"), { recursive: true });
writeFileSync(resolve(workspace, "tmp/static/meshopt.json"), JSON.stringify(report, null, 2) + "\n");
console.log(JSON.stringify(report, null, 2));
