import assert from "node:assert/strict";
import { test } from "node:test";
import { countKept, countedFetch, downloadCount } from "../src/game/loading/downloads.ts";

const g = globalThis as unknown as Record<string, unknown>;

test("downloads: a body is counted as it is read, against what its header announced; a kept copy counts apart", async () => {
  const before = downloadCount();
  g.fetch = async () => new Response(new Uint8Array(1000), { headers: { "content-length": "1000" } });
  const res = await countedFetch("/assets/a.glb");
  assert.equal(downloadCount().expected - before.expected, 1000, "announced as soon as the download starts");
  assert.equal(downloadCount().received - before.received, 0, "nothing arrived before the body is read");
  assert.equal((await res.arrayBuffer()).byteLength, 1000);
  assert.equal(downloadCount().received - before.received, 1000);

  g.fetch = async () => new Response(new Uint8Array(300));
  await (await countedFetch("/assets/b.glb")).arrayBuffer();
  const after = downloadCount();
  assert.deepEqual([after.received - before.received, after.expected - before.expected], [1300, 1300], "an unannounced body adds to what is expected");

  g.fetch = async () => new Response(null, { status: 404 });
  assert.equal((await countedFetch("/assets/missing.glb")).status, 404);
  countKept(500);
  const end = downloadCount();
  assert.deepEqual([end.received - before.received, end.kept - before.kept], [1300, 500]);
});
