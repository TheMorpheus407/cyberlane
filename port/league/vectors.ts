// The table that holds native/third_party/fdlibm/fdlibm.h to V8's bits, and a check of the Node this runs on.
//
//   node port/league/vectors.ts                  writes native/tests/league/vectors/jsmath.txt (read by jsmath.test.cpp)
//   node port/league/vectors.ts --check 200000   compares this Node's Math with jsmath.ts on that many arguments per
//                                                range and says how many differ (0 on a standard build of Node)
//
// The arguments: special values, the angles runtimeProbes.ts places Operatives at, and a sample of the ranges the
// league uses (sigmoid and the search's mutation for exp, price ratios and Box-Muller draws for log, coefficients
// for log10, angles for sin and cos). A line is `<function> <argument> <result>`, both written as JavaScript writes
// a number (`String(x)`: the shortest text that reads back to the same bits).
import { writeFileSync, mkdirSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import * as jsmath from "./jsmath.ts";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..", "..");
const OUT = join(ROOT, "native", "tests", "league", "vectors", "jsmath.txt");

const f64 = new Float64Array(1);
const u64 = new BigUint64Array(f64.buffer);
function bits(x: number): string {
  f64[0] = x;
  return u64[0].toString(16).padStart(16, "0");
}

/** A number as JavaScript writes it, with the sign of a negative zero kept. */
function text(x: number): string {
  return Object.is(x, -0) ? "-0" : String(x);
}

// The rules core's generator (packages/sim/src/math/prng.ts), so that the sample is the same on every run.
function generator(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

type Name = "exp" | "log" | "log10" | "sin" | "cos";

function ranges(next: () => number): Record<Name, (() => number)[]> {
  return {
    exp: [() => (next() - 0.5) * 40, () => next() - 0.5, () => (next() - 0.5) * 1400],
    log: [() => next() * 8 + 1e-9, () => (next() * 9000 + 100) / (next() * 9000 + 100), () => next() * 1e6],
    log10: [() => next() * 1e5 + 1e-4, () => next() * 2],
    sin: [() => 6.283185307179586 * next(), () => (next() - 0.5) * 2000],
    cos: [() => 6.283185307179586 * next(), () => (next() - 0.5) * 2000],
  };
}

const SPECIAL = [0, -0, 1, -1, 0.5, 2, 10, 1e-300, 5e-324, 1e-30, 1e300, Infinity, -Infinity, NaN, 0.34657359027997264, 1.0397207708399179, 709.782712893384, -745.1332191019411, 708.39, -708.4, 0.7853981633974483, 2.356194490192345, 3.141592653589793, 1.5707963267948966, 1e5, 123456.789, 823549.6];
const SEAT_ANGLES = Array.from({ length: 8 }, (_, seat) => (seat / 8) * Math.PI * 2);

function table(perRange: number): string[] {
  const next = generator(20261124);
  const lines: string[] = [];
  const add = (name: Name, x: number): void => {
    lines.push(`${name} ${text(x)} ${text(jsmath[name](x))}`);
  };
  const all = ranges(next);
  for (const name of Object.keys(all) as Name[]) {
    for (const x of SPECIAL) add(name, x);
    add(name, -0.5);
    if (name === "sin" || name === "cos") for (const x of SEAT_ANGLES) add(name, x);
    for (const draw of all[name]) for (let i = 0; i < perRange; i++) add(name, draw());
  }
  return lines;
}

function check(perRange: number): void {
  const next = generator(1);
  const all = ranges(next);
  let worst = 0;
  for (const name of Object.keys(all) as Name[]) {
    let n = 0;
    let differ = 0;
    let first = "";
    for (const draw of all[name]) {
      for (let i = 0; i < perRange; i++) {
        const x = draw();
        const mine = jsmath[name](x);
        const node = jsmath.native[name](x);
        n++;
        if (bits(mine) !== bits(node)) {
          differ++;
          if (first === "") first = `${name}(${x}) = ${node} here, ${mine} in V8's form`;
        }
      }
    }
    worst = Math.max(worst, differ);
    console.log(`${name.padEnd(6)} ${String(n).padStart(9)} arguments, ${String(differ).padStart(7)} differ${first ? `; first: ${first}` : ""}`);
  }
  console.log(worst === 0 ? "this Node computes these functions as V8's reference does" : "this Node is no reference for these functions (a build with fused multiply-add?); record.ts installs jsmath.ts");
}

const at = process.argv.indexOf("--check");
if (at >= 0) {
  check(Number(process.argv[at + 1] ?? 100000));
} else {
  const lines = table(120);
  mkdirSync(dirname(OUT), { recursive: true });
  writeFileSync(OUT, lines.join("\n") + "\n");
  console.log(`${lines.length} lines written to ${OUT}`);
}
