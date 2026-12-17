// CPU accounting for perfProbe.ts: the CPU seconds of a browser's process tree by process type (from /proc), and
// summaries of a Chromium CPU profile and allocation profile by kind of work and by function.
import { readdirSync, readFileSync } from "node:fs";

const TICK = 100;

/** CPU seconds used so far by the process `root` and all its descendants, summed by process type. */
export function treeCpu(root: number): Record<string, number> {
  const parent = new Map<number, number>();
  const used = new Map<number, number>();
  for (const name of readdirSync("/proc")) {
    const pid = Number(name);
    if (!pid) continue;
    try {
      const stat = readFileSync(`/proc/${pid}/stat`, "utf8");
      const f = stat.slice(stat.lastIndexOf(")") + 2).split(" ");
      parent.set(pid, Number(f[1]));
      used.set(pid, (Number(f[11]) + Number(f[12])) / TICK);
    } catch {
      // the process ended while it was read
    }
  }
  const out: Record<string, number> = { total: 0 };
  for (const [pid, secs] of used) {
    let p: number | undefined = pid;
    while (p && p !== root) p = parent.get(p);
    if (p !== root) continue;
    let cmd = "";
    try { cmd = readFileSync(`/proc/${pid}/cmdline`, "utf8").replaceAll("\0", " ").trim(); } catch { continue; }
    // Chromium's children rewrite their command line into one string; Firefox's end with the kind of process.
    const type = /--type=(\S+)/.exec(cmd)?.[1] ?? (cmd.includes("-contentproc") ? cmd.slice(cmd.lastIndexOf(" ") + 1) : "browser");
    out[type] = (out[type] ?? 0) + secs;
    out.total += secs;
  }
  return out;
}

interface Frame { functionName: string; url: string; lineNumber: number }
export interface Profile { nodes: { id: number; callFrame: Frame; children?: number[] }[]; samples: number[]; timeDeltas: number[] }
export interface HeapProfile { head: HeapNode }
interface HeapNode { callFrame: Frame; selfSize: number; children: HeapNode[] }

/** Our source files by the kind of frame work they do (matches the kinds of perfProbePage.ts). */
const KINDS: [RegExp, string][] = [
  [/\/(predict|attackPredict|timeline|nav|contactViews|net|orderGate|actionGate|castQueue)\.ts/, "predict"],
  [/\/(audio)\//, "audio"],
  [/\/(hud|menu|shop|ui|programs)\/|\/(hud|actionbar|minimap|bars|plateLayout|recap|combatNumbers\w*|statusMarks|input|pointer)\.ts/, "ui"],
  [/Fx\/|Fx\.ts|\/(vfx\w*|holograms|holoPatterns|effects|programFx|castPredict|fxLights|programLaunch)\.ts/, "effects"],
  [/\/(units|figures|figureAnim|figureShader|spring\w*|unitModels|unitAnim|structure\w+|world\w*|fog|camera|objective\w*|mapmesh|toon)\.ts|\/world\//, "scene"],
  [/\/render\//, "render"],
];

const short = (f: Frame): string => `${f.functionName || "(anonymous)"} ${f.url.replace(/^.*\/(src|deps|node_modules)\//, "")}:${f.lineNumber + 1}`;

/** Time by kind (the deepest frame from our sources decides; anything under three's render() is render), and the hottest functions. */
export function summariseProfile(p: Profile): Record<string, Record<string, number> | [string, number][]> {
  const byId = new Map(p.nodes.map((n) => [n.id, n]));
  const parent = new Map<number, number>();
  for (const n of p.nodes) for (const c of n.children ?? []) parent.set(c, n.id);
  const kindOf = new Map<number, string>();
  const kind = (id: number): string => {
    const known = kindOf.get(id);
    if (known) return known;
    const leaf = byId.get(id)!.callFrame;
    let k = leaf.functionName === "(garbage collector)" ? "gc" : leaf.functionName === "(program)" ? "native" : leaf.functionName === "(idle)" ? "idle" : "";
    for (let n: number | undefined = id; !k && n !== undefined; n = parent.get(n)) {
      const f = byId.get(n)!.callFrame;
      if (/three/.test(f.url) && f.functionName === "render") k = "render";
      else if (/\/src\//.test(f.url)) k = KINDS.find(([re]) => re.test(f.url))?.[1] ?? "frame";
    }
    k ||= "other";
    kindOf.set(id, k);
    return k;
  };
  const ms: Record<string, number> = {};
  const self = new Map<string, number>();
  const inclusive = new Map<string, number>();
  const threeBy = new Map<string, number>();
  const add = (m: Map<string, number>, k: string, d: number): void => { m.set(k, (m.get(k) ?? 0) + d); };
  let total = 0;
  p.samples.forEach((id, i) => {
    const d = (p.timeDeltas[i] ?? 0) / 1000;
    total += d;
    const k = kind(id);
    ms[k] = (ms[k] ?? 0) + d;
    const leaf = byId.get(id)!.callFrame;
    add(self, short(leaf), d);
    // Inclusive time of our own functions, and the three.js time each of them causes (its nearest caller of ours).
    const seen = new Set<string>();
    let caller = "";
    for (let n: number | undefined = id; n !== undefined; n = parent.get(n)) {
      const f = byId.get(n)!.callFrame;
      if (!/\/src\//.test(f.url)) continue;
      const name = short(f);
      caller ||= name;
      if (!seen.has(name)) add(inclusive, name, d);
      seen.add(name);
    }
    if (/three/.test(leaf.url) || (leaf.url === "" && !leaf.functionName.startsWith("("))) add(threeBy, caller || "(none)", d);
  });
  const perSecond = 1000 / Math.max(1, total);
  const top = (m: Map<string, number>, n = 30): [string, number][] => [...m].filter(([k]) => !k.startsWith("(idle)")).sort((a, b) => b[1] - a[1]).slice(0, n).map(([k, v]) => [k, +(v * perSecond).toFixed(2)]);
  return {
    msPerSecond: Object.fromEntries(Object.entries(ms).map(([k, v]) => [k, +(v * perSecond).toFixed(1)])),
    topSelfMs: top(self),
    topInclusiveMs: top(inclusive, 50),
    threeAndWebglMsByCaller: top(threeBy),
  };
}

interface TraceEvent { name: string; ph: string; ts: number; dur?: number; pid: number; tid: number; args?: { name?: string } }

/** Self time per trace event on the page's main thread (CrRendererMain of the process that ran most JavaScript). */
export function summariseTrace(events: TraceEvent[], seconds: number): [string, number][] {
  const main = new Set(events.filter((e) => e.name === "thread_name" && e.args?.name === "CrRendererMain").map((e) => `${e.pid}:${e.tid}`));
  const busy = new Map<string, number>();
  for (const e of events) if (e.ph === "X" && e.name === "FunctionCall" && main.has(`${e.pid}:${e.tid}`)) busy.set(`${e.pid}:${e.tid}`, (busy.get(`${e.pid}:${e.tid}`) ?? 0) + (e.dur ?? 0));
  const thread = [...busy].sort((a, b) => b[1] - a[1])[0]?.[0];
  const list = events.filter((e) => e.ph === "X" && `${e.pid}:${e.tid}` === thread && e.dur !== undefined).sort((a, b) => a.ts - b.ts || (b.dur ?? 0) - (a.dur ?? 0));
  const self = new Map<string, number>();
  const stack: TraceEvent[] = [];
  for (const e of list) {
    while (stack.length && stack[stack.length - 1].ts + (stack[stack.length - 1].dur ?? 0) <= e.ts) stack.pop();
    const up = stack[stack.length - 1];
    if (up) self.set(up.name, (self.get(up.name) ?? 0) - (e.dur ?? 0));
    self.set(e.name, (self.get(e.name) ?? 0) + (e.dur ?? 0));
    stack.push(e);
  }
  return [...self].sort((a, b) => b[1] - a[1]).slice(0, 30).map(([k, v]) => [k, +(v / 1000 / seconds).toFixed(2)]);
}

/** Bytes allocated per second, in total and by allocating function. */
export function summariseAllocations(h: HeapProfile, seconds: number): { mbPerSecond: number; topKbPerSecond: [string, number][] } {
  const by = new Map<string, number>();
  let total = 0;
  const walk = (n: HeapNode): void => {
    total += n.selfSize;
    const name = short(n.callFrame);
    by.set(name, (by.get(name) ?? 0) + n.selfSize);
    for (const c of n.children) walk(c);
  };
  walk(h.head);
  return {
    mbPerSecond: +(total / seconds / 1048576).toFixed(2),
    topKbPerSecond: [...by].sort((a, b) => b[1] - a[1]).slice(0, 30).map(([n, v]) => [n, +(v / seconds / 1024).toFixed(1)]),
  };
}
