import assert from "node:assert/strict";
import { after, before, test } from "node:test";
import { createServer, request } from "node:http";
import type { IncomingHttpHeaders } from "node:http";
import { mkdirSync, mkdtempSync, rmSync, symlinkSync, truncateSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { brotliCompressSync, brotliDecompressSync, gzipSync, gunzipSync } from "node:zlib";
import { serveStatic } from "../src/static.ts";

const parent = resolve("tmp/static");
mkdirSync(parent, { recursive: true });
const tmp = mkdtempSync(join(parent, "test-"));
const root = join(tmp, "public");
mkdirSync(join(root, "assets"), { recursive: true });
mkdirSync(join(root, "directory"));
const code = Buffer.from("console.log('delivery');\n".repeat(200));
writeFileSync(join(root, "index.html"), "<h1>SPA</h1>");
writeFileSync(join(root, "index.html.br"), brotliCompressSync(Buffer.from("<h1>SPA</h1>")));
for (const name of ["app.js", "assets/app-Ab12_cdE.js"]) {
  writeFileSync(join(root, name), code);
  writeFileSync(join(root, name + ".br"), brotliCompressSync(code));
  writeFileSync(join(root, name + ".gz"), gzipSync(code));
}
for (const name of ["song.ogg", "song.mp3", "unknown.xyz", "empty.ogg", ".secret"]) writeFileSync(join(root, name), name === "empty.ogg" ? "" : "0123456789");
writeFileSync(join(tmp, "secret.txt"), "outside");
symlinkSync(join(tmp, "secret.txt"), join(root, "escape.txt"));
symlinkSync(tmp, join(root, "escape"));
symlinkSync(join(tmp, "secret.txt"), join(root, "app.js.br.bad"));
writeFileSync(join(root, "large.bin"), "");
truncateSync(join(root, "large.bin"), 256 * 1024 * 1024 + 1);
const server = createServer((req, res) => {
  if (!serveStatic(root, req, res)) res.writeHead(405, { allow: "GET, HEAD" }).end();
});
let port = 0;
before(async () => {
  await new Promise<void>((r) => server.listen(0, "127.0.0.1", r));
  port = (server.address() as { port: number }).port;
});
after(async () => {
  await new Promise<void>((r, reject) => server.close((err) => err ? reject(err) : r()));
  rmSync(tmp, { recursive: true, force: true });
});
function get(path: string, headers: Record<string, string> = {}, method = "GET"): Promise<{ status: number; headers: IncomingHttpHeaders; body: Buffer }> {
  return new Promise((r, reject) => {
    const req = request({ host: "127.0.0.1", port, path, method, headers }, (res) => {
      const chunks: Buffer[] = [];
      res.on("data", (b: Buffer) => chunks.push(b));
      res.on("end", () => r({ status: res.statusCode!, headers: res.headers, body: Buffer.concat(chunks) }));
      res.on("error", reject);
    });
    req.on("error", reject); req.end();
  });
}

test("negotiates br/gzip/identity including quality, wildcard, exclusions, case, missing sidecars", async () => {
  for (const [accept, expected] of [["br, gzip", "br"], ["gzip", "gzip"], ["gzip;q=0.4, br;q=0.8, identity;q=0", "br"], ["BR;q=1, GZIP;q=1", "br"], ["*;q=1", "br"], ["br;q=0, gzip;q=0", "identity"], ["br;q=invalid, gzip;q=0", "identity"], ["gzip;q=0.5", "identity"], ["", "identity"]]) {
    const r = await get("/app.js", { "accept-encoding": accept });
    assert.equal(r.status, 200); assert.equal(r.headers["content-encoding"] ?? "identity", expected);
    assert.equal(r.headers.vary, "Accept-Encoding");
    assert.equal(Number(r.headers["content-length"]), r.body.length);
    assert.deepEqual(expected === "br" ? brotliDecompressSync(r.body) : expected === "gzip" ? gunzipSync(r.body) : r.body, code);
  }
  assert.equal((await get("/app.js", { "accept-encoding": "*;q=0" })).status, 406);
  assert.equal((await get("/unknown.xyz", { "accept-encoding": "br, identity;q=0" })).status, 406);
});

test("HEAD matches GET metadata and has no body, including missing files and ranges", async () => {
  const headers = { "accept-encoding": "br, gzip" };
  const a = await get("/app.js", headers); const b = await get("/app.js", headers, "HEAD");
  for (const h of ["content-length", "content-type", "content-encoding", "etag", "vary", "cache-control"]) assert.equal(b.headers[h], a.headers[h]);
  assert.equal(b.body.length, 0);
  assert.equal((await get("/song.ogg", { range: "bytes=2-4" }, "HEAD")).status, 200);
  const missing = await get("/missing.js", {}, "HEAD"); assert.equal(missing.status, 404); assert.equal(missing.body.length, 0);
});

test("immutable hashed assets, unversioned revalidation and representation-specific ETags", async () => {
  assert.match(String((await get("/assets/app-Ab12_cdE.js")).headers["cache-control"]), /immutable/);
  const a = await get("/app.js"); assert.match(String(a.headers["cache-control"]), /no-cache/);
  const b = await get("/app.js", { "accept-encoding": "br" }); assert.notEqual(b.headers.etag, a.headers.etag);
  const c = await get("/app.js", { "accept-encoding": "br", "if-none-match": `"other", ${b.headers.etag}` });
  assert.equal(c.status, 304); assert.equal(c.body.length, 0); assert.equal(c.headers["content-length"], undefined);
  assert.equal(c.headers.vary, "Accept-Encoding"); assert.equal(c.headers.etag, b.headers.etag);
  assert.equal((await get("/app.js", { "if-none-match": String(b.headers.etag) })).status, 200);
  assert.equal((await get("/app.js", { "if-none-match": "*" }, "HEAD")).status, 304);
  assert.equal((await get("/app.js", { "if-modified-since": String(a.headers["last-modified"]) })).status, 304);
  assert.equal((await get("/app.js", { "if-none-match": '"different"', "if-modified-since": String(a.headers["last-modified"]) })).status, 200);
  assert.equal((await get("/app.js", { "if-modified-since": "bad date" })).status, 200);
  const failed = await get("/app.js", { "if-match": '"different"' });
  assert.equal(failed.status, 412); assert.equal(failed.headers["cache-control"], "no-store");
  assert.equal((await get("/app.js", { "if-match": String(a.headers.etag) })).status, 412); // weak cannot satisfy strong comparison
  assert.equal((await get("/app.js", { "if-match": "*", "if-unmodified-since": "Thu, 01 Jan 1970 00:00:00 GMT" })).status, 200);
  assert.equal((await get("/app.js", { "if-unmodified-since": "Thu, 01 Jan 1970 00:00:00 GMT" })).status, 412);
});

test("audio MIME, bounded/open/suffix ranges, If-Range, invalid and unsatisfiable ranges", async () => {
  assert.equal((await get("/song.ogg")).headers["content-type"], "audio/ogg");
  assert.equal((await get("/song.mp3")).headers["content-type"], "audio/mpeg");
  for (const [range, body, contentRange] of [["bytes=2-4", "234", "bytes 2-4/10"], ["BYTES=2-4", "234", "bytes 2-4/10"], ["bytes=7-", "789", "bytes 7-9/10"], ["bytes=-3", "789", "bytes 7-9/10"], ["bytes=8-99", "89", "bytes 8-9/10"], ["bytes=-99", "0123456789", "bytes 0-9/10"]]) {
    const r = await get("/song.ogg", { range, "accept-encoding": "br,gzip" });
    assert.equal(r.status, 206); assert.equal(r.body.toString(), body); assert.equal(r.headers["content-range"], contentRange);
    assert.equal(r.headers["content-length"], String(body.length)); assert.equal(r.headers["content-encoding"], undefined);
  }
  for (const range of ["bytes=10-", "bytes=6-3", "bytes=-0"]) {
    const r = await get("/song.mp3", { range }); assert.equal(r.status, 416); assert.equal(r.headers["content-range"], "bytes */10"); assert.equal(r.body.length, 0); assert.equal(r.headers["cache-control"], "no-store");
  }
  assert.equal((await get("/empty.ogg", { range: "bytes=0-" })).status, 416);
  for (const range of ["bytes=0-1,4-5", "nonsense", "bytes=999999999999999999999999-"]) assert.equal((await get("/song.ogg", { range })).status, 200);
  const r = await get("/song.ogg");
  assert.equal((await get("/song.ogg", { range: "bytes=1-2", "if-range": String(r.headers["last-modified"]) })).status, 206);
  for (const validator of [String(r.headers.etag), '"other"', "Thu, 01 Jan 1970 00:00:00 GMT"]) assert.equal((await get("/song.ogg", { range: "bytes=1-2", "if-range": validator })).status, 200);
  assert.equal((await get("/song.ogg", { range: "bytes=0-1", "if-none-match": "*" })).status, 304);
  assert.equal((await get("/app.js", { range: "bytes=0-1" })).status, 200);
});

test("traversal, encoded dots/separators, malformed encoding, backslashes, nulls, symlinks", async () => {
  for (const path of ["/../secret.txt", "/%2e%2e/secret.txt", "/a/%2E%2E%2fsecret.txt", "/a\\..\\secret.txt", "/%5c..%5csecret.txt", "/bad%00.js", "/bad%0a.js", "/bad%zz.js", "/%252e%252e/secret.txt", "/escape.txt", "/escape/secret.txt", "/escape/missing", "/.secret", "/app.js.br", "/app.js.gz"]) {
    const r = await get(path); assert.ok([400, 404].includes(r.status), `${path}: ${r.status}`);
    assert.equal(r.headers["x-content-type-options"], "nosniff"); assert.equal(r.body.length, 0);
  }
});

test("no listings, SPA fallback, unknown extensions, sane file/header/URL limits, methods", async () => {
  assert.equal((await get("/directory")).status, 404); assert.equal((await get("/directory/")).status, 404);
  assert.equal((await get("/missing.js")).status, 404);
  for (const path of ["/", "/lobby/room"]) {
    const r = await get(path, { "accept-encoding": "br" }); assert.equal(r.status, 200); assert.equal(r.headers["content-encoding"], "br"); assert.equal(brotliDecompressSync(r.body).toString(), "<h1>SPA</h1>");
  }
  const unknown = await get("/unknown.xyz"); assert.equal(unknown.headers["content-type"], "application/octet-stream"); assert.equal(unknown.headers["x-content-type-options"], "nosniff");
  assert.equal((await get("/large.bin")).status, 413);
  assert.equal((await get("/" + "a".repeat(8192))).status, 414);
  assert.equal((await get("/app.js", { "accept-encoding": "a".repeat(2049) })).status, 431);
  assert.equal((await get("/song.ogg", { range: "bytes=" + "1".repeat(257) })).status, 431);
  assert.equal((await get("/app.js", {}, "POST")).status, 405);
});

test("sidecar symlinks outside the root never participate in negotiation", async () => {
  writeFileSync(join(root, "linked.js"), code);
  symlinkSync(join(tmp, "secret.txt"), join(root, "linked.js.br"));
  assert.equal((await get("/linked.js", { "accept-encoding": "br" })).headers["content-encoding"], undefined);
  assert.equal((await get("/linked.js", { "accept-encoding": "br,identity;q=0" })).status, 406);
});
