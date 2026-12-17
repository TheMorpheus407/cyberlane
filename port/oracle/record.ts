// The recorder: plays matches of the TypeScript game headless and writes their recordings.
//
//   node port/oracle/record.ts --set first [--out DIR] [--jobs N] [--only NAME] [--check] [--bare]
//       every match of port/oracle/sets/<set>.json, each in a process of its own; writes <name>.rec.xz, the streams
//       the set asks for, the raw coverage, and port/oracle/sets/<set>.index.json. With --check (or --only) the index
//       is not written: the fresh recordings are compared with it (same final hashes and file digests).
//   node port/oracle/record.ts --match '<json of one match spec>' --out DIR
//       one match in this process (what the first form starts per match).
//
// Output goes to port/oracle/out/<set>/ unless --out says otherwise; that folder is not committed, the index is.
import { spawn } from "node:child_process";
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from "node:fs";
import { register } from "node:module";
import { cpus } from "node:os";
import { join } from "node:path";
import { fileURLToPath } from "node:url";
import { contentVersion, REPO } from "./lib/core.ts";
import type { MatchRecord, MatchSpec } from "./lib/match.ts";

register("./lib/hooks.mjs", import.meta.url);

function arg(name: string): string | null {
  const i = process.argv.indexOf("--" + name);
  return i >= 0 && i + 1 < process.argv.length ? process.argv[i + 1] : null;
}
const flag = (name: string): boolean => process.argv.includes("--" + name);

const sha256 = (path: string): string => createHash("sha256").update(readFileSync(path)).digest("hex");

export type FunctionCoverage = Record<string, { functions: number; missed: string[] }>;

/** Function coverage out of the files V8 wrote for one process: per source file of the game, the named functions never entered. */
function readV8Coverage(dir: string): FunctionCoverage {
  const out: FunctionCoverage = {};
  if (!existsSync(dir)) return out;
  for (const name of readdirSync(dir)) {
    const data = JSON.parse(readFileSync(join(dir, name), "utf8")) as { result: { url: string; functions: { functionName: string; ranges: { count: number }[] }[] }[] };
    for (const script of data.result) {
      const at = script.url.indexOf("/packages/");
      if (at < 0 || !/\/packages\/(sim|protocol|botclient|script-host)\/src\//.test(script.url)) continue;
      const file = script.url.slice(at + 1);
      const entry = (out[file] ??= { functions: 0, missed: [] });
      for (const fn of script.functions) {
        if (fn.functionName === "") continue;
        entry.functions++;
        if (fn.ranges[0].count === 0) entry.missed.push(fn.functionName);
      }
    }
  }
  return out;
}

async function one(spec: MatchSpec, outDir: string): Promise<void> {
  const { recordMatch } = await import("./lib/match.ts");
  mkdirSync(outDir, { recursive: true });
  const record = await recordMatch(spec, outDir);
  writeFileSync(join(outDir, spec.name + ".result.json"), JSON.stringify(record));
}

function run(cmd: string, args: string[], env: NodeJS.ProcessEnv): Promise<{ code: number; err: string }> {
  return new Promise((resolve) => {
    const child = spawn(cmd, args, { env, stdio: ["ignore", "ignore", "pipe"] });
    let err = "";
    child.stderr.on("data", (d) => (err += String(d)));
    child.on("close", (code) => resolve({ code: code ?? 1, err }));
  });
}

export interface IndexEntry {
  name: string;
  why: string;
  map: string;
  mode: string;
  seed: number;
  ticks: number;
  windows: number;
  winner: string | null;
  stopped: boolean;
  finalHash: string;
  /** SHA-256 and size of the plain recording, and the size of the .xz that is kept. */
  sha256: string;
  bytes: number;
  xzBytes: number;
  streams: { file: string; sha256: string; bytes: number; xzBytes: number }[];
}

async function set(name: string): Promise<number> {
  const setFile = join(REPO, "port", "oracle", "sets", name + ".json");
  const data = JSON.parse(readFileSync(setFile, "utf8")) as { matches: MatchSpec[] };
  const only = arg("only");
  const check = flag("check");
  const indexFile = join(REPO, "port", "oracle", "sets", name + ".index.json");
  const outDir = arg("out") ?? join(REPO, "port", "oracle", "out", name + (check ? ".check" : ""));
  mkdirSync(outDir, { recursive: true });
  const names = new Set<string>();
  for (const m of data.matches) {
    if (names.has(m.name)) throw new Error(`set ${name}: two matches are called ${m.name}`);
    names.add(m.name);
  }
  const matches = data.matches.filter((m) => only === null || m.name === only);
  const jobs = Math.max(1, Number(arg("jobs") ?? Math.min(8, cpus().length)));
  const self = fileURLToPath(import.meta.url);
  const failed: string[] = [];
  let next = 0;
  const worker = async (): Promise<void> => {
    while (next < matches.length) {
      const spec = matches[next++];
      const cov = join(outDir, spec.name + ".v8");
      rmSync(cov, { recursive: true, force: true });
      const r = await run(process.execPath, [self, "--match", JSON.stringify(spec), "--out", outDir], { ...process.env, NODE_V8_COVERAGE: cov });
      if (r.code !== 0) {
        failed.push(spec.name);
        process.stderr.write(`${spec.name}: FAILED\n${r.err}\n`);
        continue;
      }
      const functions = readV8Coverage(cov);
      rmSync(cov, { recursive: true, force: true });
      writeFileSync(join(outDir, spec.name + ".functions.json"), JSON.stringify(functions));
      const rec = JSON.parse(readFileSync(join(outDir, spec.name + ".result.json"), "utf8")) as MatchRecord;
      process.stdout.write(`${spec.name}: ${rec.ticks} ticks, ${rec.winner ?? "stopped by the limit"}, hash ${rec.finalHash}, ${rec.seconds.toFixed(1)} s\n`);
    }
  };
  await Promise.all(Array.from({ length: jobs }, worker));
  if (failed.length > 0) {
    process.stderr.write(`${failed.length} of ${matches.length} matches failed: ${failed.join(", ")}\n`);
    return 1;
  }
  // Compress, measure, index.
  const entries: IndexEntry[] = [];
  for (const spec of matches) {
    const rec = JSON.parse(readFileSync(join(outDir, spec.name + ".result.json"), "utf8")) as MatchRecord;
    const pack = async (path: string): Promise<{ sha256: string; bytes: number; xzBytes: number }> => {
      const digest = sha256(path);
      const bytes = statSync(path).size;
      rmSync(path + ".xz", { force: true });
      const r = await run("xz", ["-T1", "-6", path], process.env);
      if (r.code !== 0) throw new Error(`xz ${path}: ${r.err}`);
      return { sha256: digest, bytes, xzBytes: statSync(path + ".xz").size };
    };
    const main = await pack(rec.file);
    const streams: IndexEntry["streams"] = [];
    for (const s of rec.streams) streams.push({ file: s.slice(outDir.length + 1) + ".xz", ...(await pack(s)) });
    entries.push({ name: spec.name, why: spec.why ?? "", map: spec.map, mode: spec.mode, seed: spec.seed, ticks: rec.ticks, windows: rec.windows, winner: rec.winner, stopped: rec.stopped, finalHash: rec.finalHash, ...main, streams });
  }
  const index = { set: name, content: contentVersion(), matches: entries };
  if ((check || only !== null) && !existsSync(indexFile)) {
    process.stdout.write(`${entries.length} recordings in ${outDir}; no index to compare with\n`);
    return 0;
  }
  if (check || only !== null) {
    const kept = JSON.parse(readFileSync(indexFile, "utf8")) as typeof index;
    let bad = 0;
    if (kept.content !== index.content) {
      process.stderr.write(`content/ has changed since the set was recorded (${kept.content.slice(0, 12)} then, ${index.content.slice(0, 12)} now): record the set again\n`);
      bad++;
    }
    for (const e of entries) {
      const k = kept.matches.find((m) => m.name === e.name);
      if (!k) {
        process.stderr.write(`${e.name}: not in the index\n`);
        bad++;
      } else if (k.sha256 !== e.sha256 || k.finalHash !== e.finalHash || JSON.stringify(k.streams.map((s) => s.sha256)) !== JSON.stringify(e.streams.map((s) => s.sha256))) {
        process.stderr.write(`${e.name}: differs from the index (final hash ${k.finalHash} then, ${e.finalHash} now)\n`);
        bad++;
      }
    }
    process.stdout.write(bad === 0 ? `${entries.length} recordings are identical to the index\n` : `${bad} differences\n`);
    return bad === 0 ? 0 : 1;
  }
  // --bare: only what a replay needs stays in the folder (for recordings that are committed).
  if (flag("bare")) for (const spec of matches) for (const ext of [".result.json", ".functions.json"]) rmSync(join(outDir, spec.name + ext), { force: true });
  writeFileSync(indexFile, JSON.stringify(index, null, 1) + "\n");
  process.stdout.write(`${entries.length} recordings in ${outDir}, index ${indexFile}\n`);
  return 0;
}

const matchJson = arg("match");
const setName = arg("set");
if (matchJson !== null) {
  await one(JSON.parse(matchJson) as MatchSpec, arg("out") ?? ".");
} else if (setName !== null) {
  process.exitCode = await set(setName);
} else {
  process.stderr.write("usage: record.ts --set <name> [--out DIR] [--jobs N] [--only NAME] [--check] | --match <json> --out DIR\n");
  process.exitCode = 1;
}
