// Plants one wrong field, for testing the explainer against the real game without a second core: plays a recording
// on the TypeScript game to a tick, takes the words of the state hash there, changes the n-th field with a given
// label, and writes the words as a replayer would dump them. The explainer must then name exactly that field.
//
//   node port/oracle/plant.ts <recording> <tick> <label> <n> <out.words>
import { writeFileSync } from "node:fs";
import { register } from "node:module";

register("./lib/hooks.mjs", import.meta.url);
const { createReference } = await import("./lib/core.ts");
const { readRecording } = await import("./lib/recording.ts");

const [recording, tickText, label, nthText, out] = process.argv.slice(2);
const rec = readRecording(recording);
const ref = await createReference(rec.header);
const tick = Number(tickText);
// Tick 0 is the world as it was created: nothing is played.
outer: for (const b of tick === 0 ? [] : rec.boundaries) {
  for (const s of b.steps) if (s.kind === "S") ref.submit(s.seat, s.command);
  for (let i = 0; i < b.ticks.length; i++) {
    ref.step();
    if (ref.tick() === tick) break outer;
    for (const l of b.late) if (l.after === i + 1) ref.submit(l.seat, l.command);
  }
}
let n = Number(nthText);
let planted = false;
const words: number[] = [];
for (const e of ref.trace()) {
  let v = e.value;
  if (e.label === label && n-- === 0) {
    planted = true;
    v = e.kind === "num" ? (v as number) + 0.5 : e.kind === "int" ? (v as number) + 1 : e.kind === "bool" ? !v : v + "x";
  }
  if (e.kind === "int") words.push((v as number) >>> 0);
  else if (e.kind === "bool") words.push(v ? 1 : 0);
  else if (e.kind === "num") {
    const u = new Uint32Array(new Float64Array([v === 0 ? 0 : (v as number)]).buffer);
    words.push(u[0], u[1]);
  } else {
    const s = v as string;
    words.push(s.length);
    for (let i = 0; i < s.length; i++) words.push(s.charCodeAt(i));
  }
}
if (!planted) throw new Error(`no field "${label}" number ${nthText} at tick ${tick}`);
writeFileSync(out, words.map((w) => w.toString(16).padStart(8, "0")).join("\n") + "\n");
