// The explainer: says what a divergence is made of. The replayer (native/oracle) finds the first tick, view or
// event list that differs and writes down what its core produced; this plays the TypeScript game from the same
// recording to the same point and names the first field that differs, its owner, both values, and the code that
// wrote the field in that tick, with the C++ file that code was translated to.
//
//   node port/oracle/explain.ts --recording R --tick T --words FILE         the state after tick T (0: as created)
//   node port/oracle/explain.ts --recording R --boundary TICK --seat S --view FILE
//   node port/oracle/explain.ts --recording R --boundary TICK --events FILE
//   node port/oracle/explain.ts --recording R --boundary TICK --seat S --commands FILE
//
// FILE is what the replayer dumped. The replayer starts this by itself; by hand it is the same call.
import { readdirSync, readFileSync, statSync } from "node:fs";
import { register } from "node:module";
import { join } from "node:path";
import type { Reference, TraceEntry } from "./lib/core.ts";
import { createReference, labelRoot, ownerOf, REPO } from "./lib/core.ts";
import { firstDifference, valueHash } from "./lib/hash.ts";
import type { Boundary, Recording } from "./lib/recording.ts";
import { readRecording } from "./lib/recording.ts";

register("./lib/hooks.mjs", import.meta.url);

function arg(name: string): string | null {
  const i = process.argv.indexOf("--" + name);
  return i >= 0 && i + 1 < process.argv.length ? process.argv[i + 1] : null;
}

const say = (text: string): void => {
  process.stdout.write("  " + text + "\n");
};

interface Visit {
  /** Before the boundary's first line is acted on. Return true to stop. */
  boundary?(b: Boundary): boolean | void;
  /** At a seat's view line, before its commands are submitted. */
  view?(b: Boundary, seat: number, recordedHash: string): boolean | void;
  /** Before the step that leads to tick `n`. */
  beforeTick?(n: number): boolean | void;
  /** After the step that led to tick `n`. */
  afterTick?(n: number, recordedHash: string): boolean | void;
}

/** Does to the reference what the recording says was done, calling `visit` on the way. */
function walk(ref: Reference, rec: Recording, visit: Visit): void {
  for (const b of rec.boundaries) {
    if (visit.boundary?.(b)) return;
    for (const step of b.steps) {
      if (step.kind === "V") {
        if (visit.view?.(b, step.seat, step.hash)) return;
      } else {
        ref.submit(step.seat, step.command);
      }
    }
    let stepped = 0;
    for (const hash of b.ticks) {
      const n = ref.tick() + 1;
      if (visit.beforeTick?.(n)) return;
      ref.step();
      if (visit.afterTick?.(n, hash)) return;
      stepped++;
      for (const l of b.late) if (l.after === stepped) ref.submit(l.seat, l.command);
    }
  }
}

// ---- which code writes a field ---------------------------------------------------------------------------------

let manifest: Map<string, string[]> | null = null;

/** The C++ files a source file was translated to, from port/manifest.json. */
function targetsOf(source: string): string {
  if (manifest === null) {
    manifest = new Map();
    const data = JSON.parse(readFileSync(join(REPO, "port", "manifest.json"), "utf8")) as { entries: { source: string; target: string[] }[] };
    for (const e of data.entries) manifest.set(e.source, e.target);
  }
  const t = manifest.get(source);
  return t ? t.filter((f) => f.endsWith(".cpp")).join(", ") || t.join(", ") : "(not in port/manifest.json)";
}

function sourceFiles(dir: string, out: string[]): void {
  for (const name of readdirSync(dir).sort()) {
    const path = join(dir, name);
    if (statSync(path).isDirectory()) sourceFiles(path, out);
    else if (name.endsWith(".ts")) out.push(path);
  }
}

/** Every place in the rules core that assigns to a property of this name, by reading the sources. */
function staticWriters(property: string): string[] {
  const files: string[] = [];
  sourceFiles(join(REPO, "packages", "sim", "src"), files);
  const safe = property.replace(/[^A-Za-z0-9_]/g, "");
  if (safe === "") return [];
  const assign = new RegExp(`\\.${safe}\\s*(=(?!=)|\\+=|-=|\\*=|/=|\\+\\+|--|\\|=|&=)|\\.${safe}\\.(push|pop|splice|shift|unshift|sort|fill|set|delete|clear)\\(|\\.${safe}\\.length\\s*=`);
  // A member of an object literal ("hp: maxHp,"), which is how entities and players are made; type declarations end in ";".
  const literal = new RegExp(`^\\s*${safe}:\\s.*,\\s*$`);
  const hits: string[] = [];
  for (const file of files) {
    if (file.endsWith("hashState.ts")) continue;
    const lines = readFileSync(file, "utf8").split("\n");
    const at: number[] = [];
    for (let i = 0; i < lines.length; i++) if ((assign.test(lines[i]) || literal.test(lines[i])) && !/^\s*(\/\/|\*|\/\*)/.test(lines[i])) at.push(i + 1);
    if (at.length > 0) hits.push(`${file.slice(REPO.length + 1)}:${at.slice(0, 6).join(",")}${at.length > 6 ? ",..." : ""}`);
  }
  return hits;
}

/** The frames of a stack that lie in the game's sources, innermost first: "packages/sim/src/systems/damage.ts:88 applyDamageQueue". */
function gameFrames(stack: string): string[] {
  const out: string[] = [];
  for (const line of stack.split("\n")) {
    const m = /at (?:(.+?) \()?(?:file:\/\/)?(.*?\/packages\/[^:)]+):(\d+):\d+\)?/.exec(line);
    if (!m) continue;
    const file = m[2].slice(m[2].indexOf("/packages/") + 1);
    out.push(`${file}:${m[3]}${m[1] ? " " + m[1] : ""}`);
  }
  return out;
}

// ---- the state after a tick ------------------------------------------------------------------------------------

function wordsOf(e: TraceEntry): number[] {
  if (e.kind === "int") return [(e.value as number) >>> 0];
  if (e.kind === "bool") return [e.value ? 1 : 0];
  if (e.kind === "num") {
    const f = new Float64Array([e.value === 0 ? 0 : (e.value as number)]);
    const u = new Uint32Array(f.buffer);
    return [u[0], u[1]];
  }
  const s = e.value as string;
  const out = [s.length];
  for (let i = 0; i < s.length; i++) out.push(s.charCodeAt(i));
  return out;
}

/** What the other core fed where the reference fed `e`, as far as its words say. */
function actualValue(e: TraceEntry, words: number[], at: number): string {
  if (at >= words.length) return "(nothing: the other core's hash ends before this field)";
  if (e.kind === "int") return String(words[at] | 0);
  if (e.kind === "bool") return words[at] === 1 ? "true" : words[at] === 0 ? "false" : `word ${words[at]}`;
  if (e.kind === "num") {
    if (at + 1 >= words.length) return "(cut off)";
    const u = new Uint32Array([words[at], words[at + 1]]);
    return String(new Float64Array(u.buffer)[0]);
  }
  const n = words[at];
  if (n > 4096 || at + n >= words.length) return `(a string of length ${n}, or the streams are out of step)`;
  let s = "";
  for (let i = 1; i <= n; i++) s += String.fromCharCode(words[at + i]);
  return JSON.stringify(s);
}

async function explainTick(rec: Recording, tick: number, wordsFile: string | null): Promise<void> {
  // First pass: the reference state after the tick, and where the two word streams part.
  const ref = await createReference(rec.header);
  let recorded = rec.initial;
  if (tick > 0) {
    walk(ref, rec, {
      afterTick(n, hash) {
        recorded = hash;
        return n === tick;
      },
    });
  }
  if (ref.tick() !== tick) {
    say(`the TypeScript game cannot reach tick ${tick} with this recording: it stands at tick ${ref.tick()}${ref.winner() !== null ? `, the match is over (winner ${ref.winner()})` : ""}.`);
    say("A core that goes on after that point did not end the match where the game does (systems/death.ts, resolveDeaths and the end of match).");
    return;
  }
  const mine = ref.hash();
  if (mine !== recorded) {
    say(`THE RECORDING IS WRONG HERE, not the core: it says ${recorded} for tick ${tick}, the TypeScript game gives ${mine} from the same commands.`);
    say("Either the file was changed or cut, or content/ or packages/ changed since it was recorded (record it again: node port/oracle/record.ts).");
  }
  if (wordsFile === null) return;
  const words = readFileSync(wordsFile, "utf8").split("\n").filter((l) => l !== "").map((l) => parseInt(l, 16));
  const entries = ref.trace();
  let at = 0;
  let found = -1;
  for (let i = 0; i < entries.length && found < 0; i++) {
    const w = wordsOf(entries[i]);
    for (let k = 0; k < w.length; k++) {
      if (at + k >= words.length || words[at + k] !== w[k]) {
        found = i;
        break;
      }
    }
    if (found < 0) at += w.length;
  }
  if (found < 0) {
    if (words.length === at && mine !== recorded) say("this core feeds the same words as the TypeScript game: the two cores agree with each other, only the recording disagrees.");
    else if (words.length === at) say("the words of the other core's hash are the same as the reference's: the fields agree and only the way the words are folded into the digest differs (math/hash.ts).");
    else say(`the other core's hash feeds ${words.length - at} more words after everything the reference feeds: something is hashed that the reference does not hash (systems/hashState.ts).`);
    return;
  }
  const e = entries[found];
  const owner = ownerOf(entries, found);
  say(`first field that differs: ${e.label}${owner ? " of " + owner : ""}`);
  say(`  expected ${e.kind === "str" ? JSON.stringify(e.value) : String(e.value)}, got ${actualValue(e, words, at)}   (field ${found + 1} of ${entries.length} in the order of systems/hashState.ts)`);
  if (/\.length$|^world\.(nextId|nextExecId|nextStatusId)$/.test(e.label)) say("  a count or an id counter differs first: something was created, removed or kept that the game does not, and every field after it is out of step.");

  // Which occurrence of this label within its owner (a list is fed with one label for all its elements).
  let nth = 0;
  for (let i = found - 1; i >= 0 && ownerOf(entries, i) === owner; i--) if (entries[i].label === e.label) nth++;

  // Second pass: stand before the tick, put a trap on the field, step, and see who wrote it.
  // The property behind the label: "hp" for "e.hp", "path" for "e.path[i]", "players" for "world.players.length".
  const property = /([A-Za-z_]+)(?:\[[^\]]*\])?$/.exec(e.label.replace(/\s*(\?\?|\?|===|!==).*$/, "").replace(/\)$/, "").replace(/\.length$/, ""))?.[1] ?? "";
  const writes: string[][] = [];
  let trapped = false;
  if (tick > 0) {
    const again = await createReference(rec.header);
    walk(again, rec, {
      beforeTick(n) {
        if (n !== tick) return false;
        const before = again.trace();
        let seen = 0;
        for (let i = 0; i < before.length; i++) {
          if (before[i].label !== e.label || ownerOf(before, i) !== owner) continue;
          if (seen++ !== nth) continue;
          const where = again.locate(before, i);
          if (where === null) break;
          let value = (where.object as Record<string, unknown>)[where.property];
          Object.defineProperty(where.object, where.property, {
            configurable: true,
            enumerable: true,
            get: () => value,
            set(v: unknown) {
              value = v;
              writes.push(gameFrames(new Error().stack ?? ""));
            },
          });
          trapped = true;
          break;
        }
        return false;
      },
      afterTick: (n) => n === tick,
    });
  }
  const fromSite = (frames: string[]): string => {
    const file = frames[0].split(":")[0];
    return `${frames[0]}${frames[1] ? "  <-  " + frames.slice(1, 4).map((f) => f.split(" ").slice(-1)[0]).join("  <-  ") : ""}\n        translated to ${targetsOf(file)}`;
  };
  if (trapped && writes.length > 0) {
    const sites = [...new Set(writes.filter((w) => w.length > 0).map(fromSite))];
    say(`written in this tick by (${writes.length} write${writes.length === 1 ? "" : "s"}, in order of first write):`);
    for (const s of sites) say("    " + s);
    return;
  }
  if (trapped) {
    say("the game did not write this field in this tick. If the other core changed it, look for a write the game does not make; if not, the field was wrong before and no hash covered it. Places that write it at all:");
  } else if (tick === 0) {
    say("the world differs as created, before any tick (world/world.ts, world/entity.ts, context.ts, content/rules.ts). Places that write this field:");
  } else {
    say(`the field cannot be trapped (${labelRoot(e.label) === "e" && !owner ? "no owner" : "it is an element of a list, a value computed for the hash, or its owner did not exist before this tick"}). Places that write it:`);
  }
  for (const w of staticWriters(property).slice(0, 12)) say(`    ${w}\n        translated to ${targetsOf(w.split(":")[0])}`);
}

// ---- views, events, commands -----------------------------------------------------------------------------------

async function explainBoundary(rec: Recording, boundaryTick: number, seat: number | null, kind: "view" | "events" | "commands", file: string): Promise<void> {
  const actual = JSON.parse(readFileSync(file, "utf8")) as unknown;
  const b = rec.boundaries.find((x) => x.tick === boundaryTick);
  if (!b) {
    say(`the recording has no window boundary at tick ${boundaryTick}.`);
    return;
  }
  if (kind === "commands") {
    const expected = b.steps
      .filter((s) => s.kind === "S" && s.seat === seat)
      .map((s) => (s as { command: unknown }).command)
      .concat(b.late.filter((l) => l.seat === seat).map((l) => l.command));
    const d = firstDifference(expected, actual);
    const spec = rec.header.players[seat as number];
    say(`seat ${seat} is played by "${spec.type}"${spec.lane ? ` (lane ${spec.lane})` : ""}. The view it answered was identical, so the player itself decided differently.`);
    if (d) say(`first difference: ${d.path}: expected ${JSON.stringify(d.expected)}, got ${JSON.stringify(d.actual)}`);
    say(`  recorded: ${JSON.stringify(expected).slice(0, 600)}`);
    const type = spec.type.split(":")[0];
    if (type === "lua" || type === "gen" || type === "assist") say("  a script package: content/scripts/<package> run by native/script (packages/script-host/src/host.ts, vm.ts, codec.ts), with the shared Lua modules in content/scripts/common.");
    else say("  a built-in bot: packages/botclient/src (bots/, brain.ts, lane.ts, shop.ts, tactic.ts, kit.ts, dodge.ts, objectives.ts) -> native/bots.");
    return;
  }
  const ref = await createReference(rec.header);
  let expected: unknown = null;
  let recordedHash = "";
  walk(ref, rec, {
    boundary(x) {
      if (x !== b || kind !== "events") return false;
      expected = JSON.parse(JSON.stringify(ref.events()));
      recordedHash = b.events?.hash ?? "";
      return true;
    },
    view(x, s, hash) {
      if (x !== b || kind !== "view" || s !== seat) return false;
      expected = JSON.parse(JSON.stringify(ref.view(s)));
      recordedHash = hash;
      return true;
    },
  });
  if (valueHash(expected) !== recordedHash) {
    say(`THE RECORDING IS WRONG HERE, not the core: it says ${recordedHash}, the TypeScript game gives ${valueHash(expected)} from the same commands.`);
    say("Either the file was changed or cut, or content/ or packages/ changed since it was recorded (record it again: node port/oracle/record.ts).");
  }
  const d = firstDifference(expected, actual);
  if (!d) {
    say("the two values are the same as JSON data; if their hashes differ, the hashing of values differs (native/oracle/json.cpp against port/oracle/lib/hash.ts).");
    return;
  }
  say(`first field that differs: ${d.path}`);
  say(`  expected ${JSON.stringify(d.expected)}, got ${JSON.stringify(d.actual)}`);
  if (kind === "events") {
    say("  the state hash was identical up to here, so the state is right and the event is recorded wrongly: systems/events.ts and the place that emits this event type");
    const type = /^\[(\d+)\]/.exec(d.path);
    const ev = type ? ((expected as { type?: string }[])[Number(type[1])] ?? null) : null;
    if (ev?.type) for (const w of staticWriters("events").filter((x) => readFileSync(join(REPO, x.split(":")[0]), "utf8").includes(`type: "${ev.type}"`)).slice(0, 8)) say(`    ${w}\n        translated to ${targetsOf(w.split(":")[0])}`);
  } else {
    const top = d.path.split(/[.[]/)[0];
    say(`  the state hash was identical up to here, so the state is right and the view shows it wrongly: view/view.ts and view/entityView.ts (-> ${targetsOf("packages/sim/src/view/view.ts")}, ${targetsOf("packages/sim/src/view/entityView.ts")})${top === "events" ? ", for events the filter in systems/events.ts" : ""}; vision itself is systems/vision.ts.`);
  }
}

const recording = arg("recording");
if (recording === null) {
  process.stderr.write("usage: explain.ts --recording R (--tick T [--words FILE] | --boundary TICK [--seat S] (--view | --events | --commands) FILE)\n");
  process.exitCode = 1;
} else {
  const rec = readRecording(recording);
  const tick = arg("tick");
  const boundary = arg("boundary");
  const seat = arg("seat");
  if (tick !== null) await explainTick(rec, Number(tick), arg("words"));
  else if (boundary !== null && arg("view") !== null) await explainBoundary(rec, Number(boundary), Number(seat), "view", arg("view") as string);
  else if (boundary !== null && arg("events") !== null) await explainBoundary(rec, Number(boundary), null, "events", arg("events") as string);
  else if (boundary !== null && arg("commands") !== null) await explainBoundary(rec, Number(boundary), Number(seat), "commands", arg("commands") as string);
  else process.exitCode = 1;
}
