// Prints "<value hash> <json>" for JSON values chosen to be awkward: numbers at the edges of a double, text outside
// ASCII, keys whose order differs between UTF-16 and UTF-8, the same object with its keys in another order.
// native/oracle/json_test --hashes <this output> computes the hashes again in C++; check.sh compares the two.
import { valueHash } from "./lib/hash.ts";

const cases: unknown[] = [
  null,
  true,
  false,
  0,
  -0,
  1,
  -1,
  0.1,
  0.1 + 0.2,
  1 / 3,
  -1e-7,
  1e21,
  1.5e300,
  5e-324,
  1.7976931348623157e308,
  9007199254740993,
  2147483648,
  -2147483649,
  123456789.12345679,
  "",
  "a",
  "Gate ö é ß",
  "tab\tquote\"backslash\\newline\n",
  "\u0001\u001f",
  "😀 beyond the first plane",
  "￿",
  [],
  {},
  [[], {}, [null]],
  [1, "1", true, null, [1.5, -1.5]],
  { a: 1, b: 2 },
  { b: 2, a: 1 },
  { "￿": 1, "😀": 2, z: 3, Z: 4, "": 5, "10": 6, "9": 7 },
  { nested: { deep: [{ x: 1e-9, y: -0 }, { x: 2.5, list: ["a", "b"] }] }, empty: {}, none: null },
  { type: "move", x: 24, y: 22.5 },
  { tick: 1170, seat: 3, winner: "B", self: { x: 61.99999999999999, y: 26.5, moving: false, credits: 410, items: ["boots", "blade"] }, others: [{ seat: 0, x: 4.99, y: 5.5 }], events: [] },
];

// Random trees from a fixed seed, so that the comparison is not only over cases someone thought of.
let state = 12345;
const rnd = (): number => {
  state = (Math.imul(state, 1103515245) + 12345) >>> 0;
  return state / 4294967296;
};
function tree(depth: number): unknown {
  const r = rnd();
  if (depth > 3 || r < 0.35) {
    const k = Math.floor(rnd() * 6);
    if (k === 0) return null;
    if (k === 1) return rnd() < 0.5;
    if (k === 2) return Math.floor(rnd() * 2000) - 1000;
    if (k === 3) return (rnd() - 0.5) * Math.pow(10, Math.floor(rnd() * 40) - 20);
    if (k === 4) return String.fromCharCode(...Array.from({ length: Math.floor(rnd() * 6) }, () => 32 + Math.floor(rnd() * 600)));
    return "k" + Math.floor(rnd() * 100);
  }
  if (r < 0.65) return Array.from({ length: Math.floor(rnd() * 5) }, () => tree(depth + 1));
  const o: Record<string, unknown> = {};
  for (let i = Math.floor(rnd() * 5); i > 0; i--) o[String.fromCharCode(97 + Math.floor(rnd() * 26), 0x3b1 + Math.floor(rnd() * 20)) + Math.floor(rnd() * 9)] = tree(depth + 1);
  return o;
}
for (let i = 0; i < 200; i++) cases.push(tree(0));

for (const c of cases) process.stdout.write(valueHash(c) + " " + JSON.stringify(c) + "\n");
