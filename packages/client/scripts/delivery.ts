// One delivery path for build, preview and development assets.
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, realpathSync, rmSync, statSync, writeFileSync } from "node:fs";
import { createHash } from "node:crypto";
import { join, resolve, sep } from "node:path";
import type { Plugin, ViteDevServer } from "vite";
import { serveStatic } from "../../server/src/static.ts";
import { compressedCopies } from "../../server/src/staticCompression.ts";

export function compressTree(root: string): void {
  for (const entry of readdirSync(root, { withFileTypes: true })) {
    const file = join(root, entry.name);
    if (entry.isDirectory()) compressTree(file);
    else if (entry.isFile() && !/\.(br|gz)$/.test(file)) {
      // Rebuilding must not leave a sidecar for a previous version of a public/ file.
      for (const suffix of ["br", "gz"]) rmSync(`${file}.${suffix}`, { force: true });
      if (statSync(file).size > 256 * 1024 * 1024) continue;
      for (const [suffix, bytes] of Object.entries(compressedCopies(file, readFileSync(file)))) writeFileSync(`${file}.${suffix}`, bytes);
    }
  }
}

export function deliveryPlugin(): Plugin {
  let outDir = "";
  let repo = "";
  let building = false;
  let cleanup = (): void => {};
  return {
    name: "cyberlane-delivery",
    configResolved(config) {
      outDir = resolve(config.root, config.build.outDir);
      repo = realpathSync(resolve(config.root, "../.."));
      building = config.command === "build";
    },
    closeBundle() { if (building) compressTree(outDir); else cleanup(); },
    configurePreviewServer(server) {
      server.middlewares.use((req, res, next) => { if (!serveStatic(outDir, req, res)) next(); });
    },
    configureServer(server: ViteDevServer) {
      // Never write into art/. Cache only requested /@fs assets, evicting around 64 MiB on disk.
      // Vite's module transformations/HMR remain Vite's responsibility; use preview or the built client behind the server (npm start)
      // for code-transfer measurements against the actual production bundle.
      const parent = join(repo, "tmp/static");
      mkdirSync(parent, { recursive: true });
      const cache = mkdtempSync(join(parent, "vite-"));
      let total = 0;
      const entries = new Map<string, { key: string; dir: string }>();
      cleanup = () => rmSync(cache, { force: true, recursive: true });
      server.httpServer?.once("close", cleanup);
      server.middlewares.use((req, res, next) => {
        const raw = (req.url ?? "").split("?")[0];
        if (!raw.startsWith("/@fs/")) return next();
        const query = new URLSearchParams((req.url ?? "").split("?")[1]);
        if (["import", "url", "raw", "gz"].some((key) => query.has(key))) return next();
        let file: string;
        try {
          const decoded = decodeURIComponent(raw.slice(4));
          if (/[\\\x00-\x1f\x7f]/.test(decoded) || decoded.split("/").some((s) => s === ".." || s === ".")) throw new Error("invalid path");
          // Only the assets under art/ are this middleware's. Everything else under /@fs (the workspace packages'
          // sources, Vite's own client files) is Vite's to serve, within its fs.allow.
          if (!decoded.startsWith(join(repo, "art") + sep)) return next();
          file = realpathSync(decoded);
          if (!file.startsWith(join(repo, "art") + sep) || !statSync(file).isFile()) throw new Error("outside art");
        } catch {
          res.writeHead(404, { "x-content-type-options": "nosniff", "content-length": "0" }).end(); return;
        }
        const st = statSync(file);
        if (st.size > 256 * 1024 * 1024) { res.writeHead(413).end(); return; }
        const key = `${st.size}-${st.mtimeMs}-${st.ctimeMs}`;
        let entry = entries.get(file);
        if (entry?.key !== key) {
          // One oversized source may temporarily exceed the disk-cache budget until the next miss.
          if (total > 64 * 1024 * 1024) {
            for (const e of entries.values()) rmSync(e.dir, { force: true, recursive: true });
            entries.clear(); total = 0;
          }
          if (entry) rmSync(entry.dir, { force: true, recursive: true });
          const dir = join(cache, createHash("sha256").update(file).digest("hex"));
          mkdirSync(dir, { recursive: true });
          const name = "asset" + file.slice(file.lastIndexOf("."));
          const bytes = readFileSync(file);
          writeFileSync(join(dir, name), bytes);
          total += bytes.length;
          for (const [suffix, data] of Object.entries(compressedCopies(file, bytes))) {
            writeFileSync(join(dir, `${name}.${suffix}`), data); total += data.length;
          }
          entry = { key, dir }; entries.set(file, entry);
        }
        const old = req.url;
        req.url = "/asset" + file.slice(file.lastIndexOf("."));
        try { if (!serveStatic(entry.dir, req, res, true)) next(); } finally { req.url = old; }
      });
    },
  };
}
