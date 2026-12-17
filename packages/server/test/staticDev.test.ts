import assert from "node:assert/strict";
import { test } from "node:test";
import { readFileSync } from "node:fs";
import { request } from "node:http";
import { resolve } from "node:path";
import { brotliDecompressSync } from "node:zlib";
import { createServer } from "vite";
import { deliveryPlugin } from "../../client/scripts/delivery.ts";
import { gzAssetsPlugin } from "../../client/scripts/gzAssets.ts";

test("Vite uses negotiated asset bytes, preserves ?url modules and maps legacy ?gz to ordinary URLs", async () => {
  const root = resolve("packages/client");
  const model = resolve("art/models/operatives/hush/hush.glb");
  const vite = await createServer({
    configFile: false, root, plugins: [gzAssetsPlugin(), deliveryPlugin()],
    server: { host: "127.0.0.1", port: 0, open: false, hmr: false, fs: { allow: [resolve(".")] } },
    optimizeDeps: { noDiscovery: true, include: [] },
  });
  try {
    await vite.listen();
    const port = (vite.httpServer!.address() as { port: number }).port;
    const get = (path: string, headers: Record<string, string> = {}): Promise<{ status: number; headers: import("node:http").IncomingHttpHeaders; body: Buffer }> => new Promise((r, reject) => {
      const req = request({ host: "127.0.0.1", port, path, headers }, (res) => {
        const buffers: Buffer[] = []; res.on("data", (b: Buffer) => buffers.push(b));
        res.on("end", () => r({ status: res.statusCode!, headers: res.headers, body: Buffer.concat(buffers) })); res.on("error", reject);
      }); req.on("error", reject); req.end();
    });
    const path = "/@fs" + model;
    const asset = await get(path, { "accept-encoding": "br, gzip" });
    assert.equal(asset.status, 200); assert.equal(asset.headers["content-type"], "model/gltf-binary");
    assert.equal(asset.headers["content-encoding"], "br"); assert.equal(asset.headers.vary, "Accept-Encoding");
    assert.deepEqual(brotliDecompressSync(asset.body), readFileSync(model));
    assert.equal(asset.headers["content-length"], String(asset.body.length));
    assert.match(String(asset.headers["cache-control"]), /no-cache/);
    assert.equal((await get(path, { "accept-encoding": "br", "if-none-match": String(asset.headers.etag) })).status, 304);
    const module = await get(path + "?url&import");
    assert.equal(module.status, 200); assert.match(module.body.toString(), /export default/);
    const legacy = await vite.transformRequest(path + "?gz");
    assert.ok(legacy); assert.match(legacy.code, /export default/);
    assert.ok(legacy.code.includes("hush.glb")); assert.ok(!legacy.code.includes("hush.glb.gz"));
    // Everything under /@fs that is not an asset stays Vite's: the workspace packages' sources are loaded this way
    // by the page (the client imports @cyberlane/protocol, sim and botclient). Answering them with 404 left the
    // dev server with a white page.
    const source = await get("/@fs" + resolve("packages/protocol/src/index.ts")); assert.equal(source.status, 200);
    const traversal = await get("/@fs" + resolve("art") + "/%2e%2e/package.json"); assert.equal(traversal.status, 404);
  } finally { await vite.close(); }
});
