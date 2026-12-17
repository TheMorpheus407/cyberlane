// Build-time sidecars only: no compression work on a game server's request path.
import { constants, createReadStream, closeSync, fstatSync, openSync, realpathSync, statSync } from "node:fs";
import type { IncomingMessage, ServerResponse } from "node:http";
import { dirname, extname, resolve, sep } from "node:path";

const TYPES: Record<string, string> = {
  ".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8",
  ".mjs": "text/javascript; charset=utf-8", ".css": "text/css; charset=utf-8",
  ".json": "application/json", ".map": "application/json", ".svg": "image/svg+xml",
  ".png": "image/png", ".jpg": "image/jpeg", ".jpeg": "image/jpeg", ".webp": "image/webp",
  ".avif": "image/avif", ".glb": "model/gltf-binary", ".gltf": "model/gltf+json",
  ".wasm": "application/wasm", ".ico": "image/x-icon", ".txt": "text/plain; charset=utf-8",
  ".ogg": "audio/ogg", ".mp3": "audio/mpeg", ".wav": "audio/wav", ".m4a": "audio/mp4",
  ".ktx2": "image/ktx2", ".bin": "application/octet-stream", ".woff2": "font/woff2",
  ".bmp": "image/bmp", ".tga": "image/x-tga", ".hdr": "image/vnd.radiance",
};
const AUDIO = new Set([".ogg", ".mp3", ".wav", ".m4a"]);
const MAX_FILE = 256 * 1024 * 1024;
const MAX_URL = 8192;

/** Vite/Rollup's default eight-character content hash, only inside assets/. */
export function immutableAsset(path: string): boolean {
  return /^\/assets\/[^/]+-[A-Za-z0-9_-]{8}\.[a-z0-9]+$/.test(path);
}

function safeFile(root: string, file: string): string | null {
  try {
    const real = realpathSync(file);
    if (!real.startsWith(root + sep) || !statSync(real).isFile()) return null;
    return real;
  } catch { return null; }
}

/** Quality values are case insensitive; identity is allowed unless explicitly excluded. */
export function encodingQualities(header: string | undefined): Record<string, number> {
  const values: Record<string, number> = Object.create(null) as Record<string, number>;
  for (const item of (header ?? "").toLowerCase().split(",")) {
    const match = /^\s*([a-z*][a-z0-9*-]*)\s*(?:;\s*q\s*=\s*(0(?:\.\d{0,3})?|1(?:\.0{0,3})?))?\s*$/.exec(item);
    if (match) values[match[1]] = Number(match[2] ?? 1);
    else {
      const name = item.trim().split(/[;\s]/)[0];
      if (name) values[name] = 0; // malformed quality never grants permission
    }
  }
  return {
    br: values.br ?? values["*"] ?? 0,
    gzip: values.gzip ?? values["*"] ?? 0,
    identity: values.identity ?? (values["*"] === 0 ? 0 : 1),
  };
}

function tagMatches(header: string, etag: string, weak: boolean): boolean {
  return header.split(",").some((t) => {
    t = t.trim();
    return t === "*" || (weak ? t.replace(/^W\//, "") === etag.replace(/^W\//, "") : !t.startsWith("W/") && t === etag);
  });
}

function dateAllows(header: string | string[] | undefined, modified: number): boolean {
  return typeof header === "string" && Number.isFinite(Date.parse(header)) && Math.floor(modified / 1000) <= Math.floor(Date.parse(header) / 1000);
}

/** Handles static requests, including errors and unsupported methods.
 * Deploy a trusted, read-only build tree; replace builds atomically rather than editing live files.
 */
export function serveStatic(rootDir: string, req: IncomingMessage, res: ServerResponse, revalidate = false): boolean {
  res.setHeader("x-content-type-options", "nosniff");
  const fail = (status: number): true => {
    res.writeHead(status, { "cache-control": "no-store", "content-length": "0" });
    res.end();
    return true;
  };
  if (req.method !== "GET" && req.method !== "HEAD") {
    res.setHeader("allow", "GET, HEAD");
    return fail(405);
  }
  const url = req.url ?? "/";
  if (url.length > MAX_URL) return fail(414);
  if ((req.headers["accept-encoding"]?.length ?? 0) > 2048 || (req.headers.range?.length ?? 0) > 256) return fail(431);
  let path: string;
  try { path = decodeURIComponent(url.split("?")[0]); } catch { return fail(400); }
  if (!path.startsWith("/") || /[\\\x00-\x1f\x7f]/.test(path) || path.split("/").some((p) => p === ".." || p === ".")) return fail(400);
  // Sidecars and dotfiles are never public URLs. In particular, no source-control files.
  if (path.split("/").some((p) => p.startsWith(".")) || /\.(br|gz)$/i.test(path)) return fail(404);
  if (path === "/") path = "/index.html";
  let root: string;
  try { root = realpathSync(resolve(rootDir)); } catch { return fail(404); }
  const requested = resolve(root, "." + path);
  if (requested !== root && !requested.startsWith(root + sep)) return fail(400);
  let file = safeFile(root, requested);
  if (!file) {
    // A real directory (or a symlink escaping the tree) is never a SPA route.
    try { statSync(requested); return fail(404); } catch { /* missing route */ }
    // Missing descendants of an escaping symlink must not become valid SPA routes either.
    for (let parent = dirname(requested); parent !== root; parent = dirname(parent)) {
      try {
        const real = realpathSync(parent);
        if (!real.startsWith(root + sep)) return fail(404);
        break;
      } catch { /* look for the nearest existing ancestor */ }
    }
    if (extname(path) !== "") return fail(404);
    file = safeFile(root, resolve(root, "index.html"));
    path = "/index.html";
  }
  if (!file) return fail(404);
  const extension = extname(path).toLowerCase();
  const audio = AUDIO.has(extension);
  const qualities = encodingQualities(req.headers["accept-encoding"]);
  const variants = [
    { encoding: "br", file: audio ? null : safeFile(root, file + ".br") },
    { encoding: "gzip", file: audio ? null : safeFile(root, file + ".gz") },
    { encoding: "identity", file },
  ].filter((v) => v.file && qualities[v.encoding] > 0)
    .sort((a, b) => qualities[b.encoding] - qualities[a.encoding]);
  const chosen = variants.find((v) => v.file);
  res.setHeader("vary", "Accept-Encoding");
  if (!chosen?.file) return fail(406);
  let fd: number;
  try { fd = openSync(chosen.file, constants.O_RDONLY | constants.O_NOFOLLOW | constants.O_NONBLOCK); } catch { return fail(404); }
  const st = fstatSync(fd);
  if (!st.isFile() || st.size > MAX_FILE) { closeSync(fd); return fail(413); }
  const end = (status: number): true => {
    closeSync(fd);
    if (status >= 400) res.setHeader("cache-control", "no-store");
    if (status === 412) { res.removeHeader("content-encoding"); res.setHeader("content-length", "0"); }
    res.writeHead(status); res.end(); return true;
  };
  const modified = st.mtimeMs;
  // Weak validator: stat metadata, scoped to the selected representation. No whole-file read per request.
  const etag = `W/"${st.ino.toString(16)}-${st.size.toString(16)}-${st.mtimeMs.toString(16)}-${st.ctimeMs.toString(16)}-${chosen.encoding}"`;
  res.setHeader("content-type", TYPES[extension] ?? "application/octet-stream");
  res.setHeader("cache-control", !revalidate && immutableAsset(path) ? "public, max-age=31536000, immutable" : "public, no-cache");
  res.setHeader("etag", etag);
  res.setHeader("last-modified", new Date(modified).toUTCString());
  if (chosen.encoding !== "identity") res.setHeader("content-encoding", chosen.encoding);
  if (audio) res.setHeader("accept-ranges", "bytes");
  const h = req.headers;
  if (h["if-match"] !== undefined && !tagMatches(h["if-match"], etag, false)) return end(412);
  if (h["if-match"] === undefined && h["if-unmodified-since"] !== undefined && Number.isFinite(Date.parse(h["if-unmodified-since"])) && !dateAllows(h["if-unmodified-since"], modified)) return end(412);
  if (h["if-none-match"] !== undefined ? tagMatches(h["if-none-match"], etag, true) : dateAllows(h["if-modified-since"], modified)) return end(304);
  let start = 0;
  let stop = st.size - 1;
  let status = 200;
  // Range is defined for GET. Weak validators cannot satisfy If-Range; dates can.
  if (audio && req.method === "GET" && h.range && (!h["if-range"] || dateAllows(h["if-range"], modified))) {
    const match = /^bytes=(\d*)-(\d*)$/i.exec(h.range);
    if (match && (match[1] || match[2])) {
      const a = match[1] ? Number(match[1]) : null;
      const b = match[2] ? Number(match[2]) : null;
      if ((a !== null && !Number.isSafeInteger(a)) || (b !== null && !Number.isSafeInteger(b))) {
        // Oversized or malformed ranges are ignored, as are multipart ranges.
      } else {
        start = a === null ? Math.max(0, st.size - (b ?? 0)) : a;
        stop = a === null || b === null ? st.size - 1 : Math.min(b, st.size - 1);
        if (start >= st.size || stop < start || (a === null && b === 0)) {
          res.setHeader("content-range", `bytes */${st.size}`);
          res.setHeader("content-length", "0");
          return end(416);
        }
        status = 206;
        res.setHeader("content-range", `bytes ${start}-${stop}/${st.size}`);
      }
    }
  }
  res.setHeader("content-length", String(status === 206 ? stop - start + 1 : st.size));
  if (req.method === "HEAD" || st.size === 0) return end(status);
  res.writeHead(status);
  const stream = createReadStream(chosen.file, { fd, autoClose: true, start, end: stop });
  stream.on("error", () => res.destroy());
  res.on("close", () => stream.destroy());
  stream.pipe(res);
  return true;
}
