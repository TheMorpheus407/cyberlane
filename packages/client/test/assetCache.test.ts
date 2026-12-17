import assert from "node:assert/strict";
import { test } from "node:test";
import { fetchKept, hashedStem } from "../src/game/assetCache.ts";

/** The browser's cache storage, as far as the store uses it. */
class FakeCache {
  readonly entries = new Map<string, Response>();
  async match(key: string): Promise<Response | undefined> {
    return this.entries.get(key)?.clone();
  }
  async put(key: string, res: Response): Promise<void> {
    this.entries.set(key, res);
  }
  async keys(): Promise<{ url: string }[]> {
    return [...this.entries.keys()].map((url) => ({ url }));
  }
  async delete(key: string): Promise<boolean> {
    return this.entries.delete(key);
  }
}

const cache = new FakeCache();
const requests: { url: string; tag: string | null }[] = [];
let serve: (url: string, tag: string | null) => Response = () => new Response(null, { status: 404 });
const g = globalThis as unknown as Record<string, unknown>;
g.caches = { open: async () => cache };
g.location = { href: "http://127.0.0.1:5173/" };
g.fetch = async (url: string, init?: { headers?: Record<string, string> }) => {
  const tag = init?.headers?.["if-none-match"] ?? null;
  requests.push({ url, tag });
  return serve(url, tag);
};
const settle = (): Promise<void> => new Promise((r) => setTimeout(r, 5));
const text = (b: ArrayBuffer): string => new TextDecoder().decode(b);

test("kept copies: a build's immutable file comes from the store the second time, with no request", async () => {
  serve = () => new Response("ultra-1", { headers: { "cache-control": "public, max-age=31536000, immutable", etag: "W/\"a\"" } });
  const first = await fetchKept("/assets/holdfast-ultra-AbC_1-2x.glb");
  assert.deepEqual([text(first.bytes), first.kept], ["ultra-1", false]);
  await settle();
  const second = await fetchKept("/assets/holdfast-ultra-AbC_1-2x.glb");
  assert.deepEqual([text(second.bytes), second.kept, requests.length], ["ultra-1", true, 1]);
});

test("kept copies: a new build's file replaces the old one in the store", async () => {
  serve = () => new Response("ultra-2", { headers: { "cache-control": "public, max-age=31536000, immutable" } });
  await fetchKept("/assets/holdfast-ultra-Zz9_8-7y.glb");
  await settle();
  assert.deepEqual([...cache.entries.keys()], ["http://127.0.0.1:5173/assets/holdfast-ultra-Zz9_8-7y.glb"]);
});

test("kept copies: the dev server's file is asked for with its tag and taken from the store when unchanged", async () => {
  let version = "1";
  serve = (_url, tag) => (tag === `"v${version}"`
    ? new Response(null, { status: 304 })
    : new Response(`dev-${version}`, { headers: { "cache-control": "public, no-cache", etag: `"v${version}"` } }));
  const url = "/@fs/repo/art/world/gen/buildings/holdfast-ultra.glb";
  assert.equal((await fetchKept(url)).kept, false);
  await settle();
  const again = await fetchKept(url);
  assert.deepEqual([text(again.bytes), again.kept, requests.at(-1)?.tag], ["dev-1", true, "\"v1\""]);
  version = "2";
  const changed = await fetchKept(url);
  assert.deepEqual([text(changed.bytes), changed.kept], ["dev-2", false]);
  serve = () => new Response(null, { status: 500 });
  await assert.rejects(fetchKept("/@fs/repo/art/missing.glb"), /HTTP 500/);
});

test("kept copies: only a build's hashed names are replaced by stem", () => {
  assert.equal(hashedStem("http://h/assets/node-ultra-AbC_1-2x.glb"), "http://h/assets/node-ultra.glb");
  assert.equal(hashedStem("http://h/@fs/repo/art/world/gen/holdfast/node.glb"), null);
});
