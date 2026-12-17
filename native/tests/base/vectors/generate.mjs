// Computes with Node the values that native/base must reproduce and writes them to vectors.json next to this file.
// The tests in native/tests/base read that file and compare bit for bit.
// usage: node native/tests/base/vectors/generate.mjs      (Node 22.18 or newer; run from the repository root)
// Run it again only when a case is added; the file it writes is committed.
import { readdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { createHasher } from "../../../../packages/sim/src/math/hash.ts";
import { createPrng } from "../../../../packages/sim/src/math/prng.ts";

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = join(HERE, "..", "..", "..", "..");
const rng = createPrng(20261124);

// A double travels as the sixteen hex digits of its bits, so that NaN, the infinities and -0 survive JSON.
const f64 = new Float64Array(1);
const u32 = new Uint32Array(f64.buffer);
function bits(x) {
  f64[0] = x;
  return u32[1].toString(16).padStart(8, "0") + u32[0].toString(16).padStart(8, "0");
}
function fromWords(hi, lo) {
  u32[1] = hi;
  u32[0] = lo;
  return f64[0];
}
function word() {
  return Math.floor(rng.next() * 4294967296);
}
/** A double with random bits: any exponent, any mantissa. */
function anyDouble() {
  return fromWords(word(), word());
}
/** A double of ordinary size with a fractional part. */
function plainDouble() {
  return (rng.next() - 0.5) * 10 ** (rng.int(12) - 3);
}

const SPECIAL = [
  0, -0, 1, -1, 0.5, -0.5, 1.5, -1.5, 2.5, -2.5, 0.49999999999999994, -0.49999999999999994, 0.5000000000000001,
  4503599627370495.5, 4503599627370496, 4503599627370497, 9007199254740991, 9007199254740992, -9007199254740992,
  2147483647, 2147483648, -2147483648, -2147483649, 4294967295, 4294967296, 4294967297, 1e21, 1e-7, 1e-6, 123456789012345680000,
  1.7976931348623157e308, 5e-324, 2.2250738585072014e-308, NaN, Infinity, -Infinity, 0.1, 0.2, 0.30000000000000004, 1 / 3, 100, 1e300,
  -1e-300, 255, 256, 65535, 65536, 0.000001234, 1234.5678, 25, 1.005, 1.255, 8.345, 0.045, 1e20, 123.456, -7.5,
];
const numbers = SPECIAL.slice();
for (let i = 0; i < 300; i++) numbers.push(anyDouble());
for (let i = 0; i < 300; i++) numbers.push(plainDouble());
for (let i = 0; i < 100; i++) numbers.push(rng.int(2000001) - 1000000);
for (let i = 0; i < 100; i++) numbers.push((rng.int(2000001) - 1000000) / 2);

// ---- arithmetic ---------------------------------------------------------------------------------------------------
const unary = numbers.map((x) => ({
  x: bits(x),
  round: bits(Math.round(x)),
  floor: bits(Math.floor(x)),
  ceil: bits(Math.ceil(x)),
  trunc: bits(Math.trunc(x)),
  abs: bits(Math.abs(x)),
  sqrt: bits(Math.sqrt(x)),
  sign: bits(Math.sign(x)),
  toInt32: x | 0,
  toUint32: x >>> 0,
  bitNot: ~x,
  isInteger: Number.isInteger(x),
  isSafeInteger: Number.isSafeInteger(x),
  truthy: !!x,
  str: String(x),
}));

const binary = [];
for (let i = 0; i < 1500; i++) {
  const a = numbers[rng.int(numbers.length)];
  const b = numbers[rng.int(numbers.length)];
  binary.push({
    a: bits(a),
    b: bits(b),
    max: bits(Math.max(a, b)),
    min: bits(Math.min(a, b)),
    mod: bits(a % b),
    imul: Math.imul(a, b),
    and: a & b,
    or: a | b,
    xor: a ^ b,
    shl: a << b,
    shr: a >> b,
    ushr: a >>> b,
  });
}

// ---- numbers and text ---------------------------------------------------------------------------------------------
const toFixed = [];
for (const x of numbers) {
  if (!Number.isFinite(x) && !Number.isNaN(x)) continue;
  for (const d of [0, 2, 7]) toFixed.push({ x: bits(x), digits: d, text: x.toFixed(d) });
}
const toRadix = [];
for (let i = 0; i < 200; i++) {
  const x = i < 100 ? word() : rng.int(2000001) - 1000000;
  for (const radix of [2, 8, 16, 36]) toRadix.push({ x, radix, text: x.toString(radix) });
}
const NUMBER_TEXTS = [
  "", " ", "0", "-0", "+5", "5.", ".5", "-.5e3", "1e3", "1E-3", "1e", "1e+", "0x1f", "0X1F", "0b101", "0o17", "12px", "px", " 42 ", "\n7\t",
  "Infinity", "-Infinity", "+Infinity", "infinity", "NaN", "1_000", "1,5", "--1", "1.2.3", "00012", "1e400", "-1e400", "1e-400", "0.1",
  "9007199254740993", "123456789012345678901234567890", ".", "+", "-", "0x", "0xg", "1e5x", "  12.5e-1abc", " 5 ", "7fff", "z", "-ff",
];
const parsing = NUMBER_TEXTS.map((text) => ({
  text,
  number: bits(Number(text)),
  parseFloat: bits(parseFloat(text)),
  parseInt: bits(parseInt(text)),
  parseInt16: bits(parseInt(text, 16)),
  parseInt36: bits(parseInt(text, 36)),
}));

// ---- strings ------------------------------------------------------------------------------------------------------
const ALPHABET = ["a", "b", "Z", "0", "9", "_", "-", ".", " ", "é", "ß", "€", "中", " ", "😀", "", "￿", "~", "A", "z"];
function randomString(maxLength) {
  let s = "";
  const n = rng.int(maxLength + 1);
  for (let i = 0; i < n; i++) s += ALPHABET[rng.int(ALPHABET.length)];
  return s;
}
const STRINGS = ["", "a", "abc", "A.mid.outer", "héllo wörld", "😀", "😀", "😀", "  trim me \t\n", " x "];
for (let i = 0; i < 60; i++) STRINGS.push(randomString(8));
const strings = STRINGS.map((s) => {
  const from = rng.int(7) - 3;
  const to = rng.int(9) - 3;
  const codes = [];
  for (let i = -1; i <= s.length; i++) codes.push(bits(s.charCodeAt(i)));
  return {
    s,
    length: s.length,
    codes,
    from,
    to,
    slice: s.slice(from, to),
    sliceFrom: s.slice(from),
    substring: s.substring(from, to),
    charAt: s.charAt(Math.max(0, from)),
    padStart: s.padStart(to + 6, "ab"),
    padEnd: s.padEnd(to + 6),
    trim: s.trim(),
    indexOf: s.indexOf("a", Math.max(0, from)),
    lastIndexOf: s.lastIndexOf("a"),
    repeat: s.repeat(2),
    json: JSON.stringify(s),
  };
});
const comparisons = [];
for (let i = 0; i < 600; i++) {
  const a = STRINGS[rng.int(STRINGS.length)];
  const b = rng.int(4) === 0 ? a + randomString(2) : STRINGS[rng.int(STRINGS.length)];
  comparisons.push({ a, b, order: a < b ? -1 : a > b ? 1 : 0 });
}
// localeCompare: the game sorts ids and names this way; printable ASCII is what they consist of.
const ASCII = [];
for (let c = 32; c < 127; c++) ASCII.push(String.fromCharCode(c));
function asciiString(maxLength) {
  let s = "";
  const n = 1 + rng.int(maxLength);
  for (let i = 0; i < n; i++) s += "abAB01._- xyzXYZ"[rng.int(16)];
  return s;
}
const collation = [];
const collationOrder = ASCII.slice().sort((a, b) => a.localeCompare(b, "en")).join("");
for (let i = 0; i < 600; i++) {
  const a = asciiString(5);
  const b = rng.int(3) === 0 ? a.toUpperCase() : asciiString(5);
  collation.push({ a, b, order: Math.sign(a.localeCompare(b, "en")) });
}

// ---- sorting ------------------------------------------------------------------------------------------------------
// Each case sorts elements [key, serial] with one of three comparators and records the order of the serials:
//   numeric        a.key - b.key                    consistent; ties show stability
//   neverEqual     a.key < b.key ? -1 : 1           inconsistent for ties: the result depends on the algorithm
//   random         a seeded generator's answer      pure noise: equal results mean the same comparisons were made
function makeKeys(n, shape, keySeed) {
  // The keys are not stored: the test makes them again from the seed with the same steps.
  const g = createPrng(keySeed);
  const keys = [];
  for (let i = 0; i < n; i++) {
    if (shape === "random") keys.push(g.int(n + 1));
    else if (shape === "few") keys.push(g.int(4));
    else if (shape === "ascending") keys.push(g.int(20) === 0 ? i - g.int(10) : i);
    else if (shape === "descending") keys.push(g.int(20) === 0 ? n - i + g.int(10) : n - i);
    else keys.push(Math.floor(i / 37) % 2 === 0 ? i : n - i);
  }
  return keys;
}
const sorting = [];
const SIZES = [0, 1, 2, 3, 5, 8, 16, 31, 32, 33, 63, 64, 65, 100, 127, 128, 129, 200, 257, 500, 1000, 2500, 6000];
for (const n of SIZES) {
  for (const shape of ["random", "few", "ascending", "descending", "runs"]) {
    for (const comparator of ["numeric", "neverEqual", "random"]) {
      const keySeed = word();
      const keys = makeKeys(n, shape, keySeed);
      const seed = word();
      const noise = createPrng(seed);
      const items = keys.map((key, serial) => ({ key, serial }));
      if (comparator === "numeric") items.sort((a, b) => a.key - b.key);
      else if (comparator === "neverEqual") items.sort((a, b) => (a.key < b.key ? -1 : 1));
      else items.sort(() => noise.int(3) - 1);
      const order = createHasher();
      for (const item of items) order.int(item.serial);
      sorting.push({ n, shape, comparator, keySeed, seed, order: n <= 16 ? items.map((item) => item.serial) : null, digest: order.digest() });
    }
  }
}
const defaultSort = {
  numbers: [10, 9, 1, 100, -1, 2, 1e21, 0.5, -10, 80, 8],
  strings: ["b", "a", "B", "A", "10", "9", "é", "z", "", "ab", "a.b", "a-b", "a_b", "😀", ""],
};
defaultSort.numbersSorted = defaultSort.numbers.slice().sort();
defaultSort.stringsSorted = defaultSort.strings.slice().sort();

// ---- the state hash -----------------------------------------------------------------------------------------------
const hashing = [];
for (let c = 0; c < 40; c++) {
  const h = createHasher();
  const ops = [];
  const count = c === 0 ? 0 : 1 + rng.int(60);
  for (let i = 0; i < count; i++) {
    const kind = rng.int(4);
    if (kind === 0) {
      const x = numbers[rng.int(numbers.length)];
      h.num(x);
      ops.push({ op: "num", x: bits(x) });
    } else if (kind === 1) {
      const x = numbers[rng.int(numbers.length)];
      h.int(x);
      ops.push({ op: "int", x: bits(x) });
    } else if (kind === 2) {
      const x = rng.int(2) === 1;
      h.bool(x);
      ops.push({ op: "bool", b: x });
    } else {
      const s = STRINGS[rng.int(STRINGS.length)];
      h.str(s);
      ops.push({ op: "str", s });
    }
  }
  hashing.push({ ops, digest: h.digest() });
}

// ---- iteration order ----------------------------------------------------------------------------------------------
const KEYS = ["b", "a", "10", "9", "1", "01", "-1", "1.5", "4294967294", "4294967295", "x", "0", "", "c"];
const ordering = [];
for (let c = 0; c < 60; c++) {
  const map = new Map();
  const object = {};
  const ops = [];
  const count = 1 + rng.int(40);
  for (let i = 0; i < count; i++) {
    const key = KEYS[rng.int(KEYS.length)];
    if (rng.int(4) === 0) {
      map.delete(key);
      delete object[key];
      ops.push({ op: "delete", key });
    } else {
      map.set(key, i);
      object[key] = i;
      ops.push({ op: "set", key, value: i });
    }
  }
  ordering.push({ ops, mapKeys: [...map.keys()], mapValues: [...map.values()], objectKeys: Object.keys(object), objectValues: Object.values(object) });
}
// A walk that changes the map it walks: deleted entries are skipped, added ones are visited.
const liveWalk = (() => {
  const map = new Map([[1, "a"], [2, "b"], [3, "c"], [4, "d"]]);
  const seen = [];
  for (const [key] of map) {
    seen.push(key);
    if (key === 1) map.delete(2);
    if (key === 3) map.set(5, "e");
    if (key === 4) map.set(1, "again");
    if (seen.length > 20) break;
  }
  return { seen, keys: [...map.keys()] };
})();

// ---- JSON ---------------------------------------------------------------------------------------------------------
function digestOf(text) {
  const h = createHasher();
  h.str(text);
  return h.digest();
}
const jsonFiles = [];
function walk(dir) {
  for (const entry of readdirSync(join(ROOT, dir), { withFileTypes: true }).sort((a, b) => (a.name < b.name ? -1 : 1))) {
    const path = `${dir}/${entry.name}`;
    if (entry.isDirectory()) walk(path);
    else if (entry.name.endsWith(".json")) {
      const value = JSON.parse(readFileSync(join(ROOT, path), "utf8"));
      const compact = JSON.stringify(value);
      const pretty = JSON.stringify(value, null, 2);
      jsonFiles.push({ path: path.slice("content/".length), compactLength: compact.length, compact: digestOf(compact), pretty: digestOf(pretty) });
    }
  }
}
walk("content");
const JSON_TEXTS = [
  '{"b":1,"a":[1,2,{"x":null}],"10":true,"9":false,"s":"q\\"\\\\\\/\\b\\f\\n\\r\\t\\u00e9\\ud83d\\ude00"}',
  "[]", "{}", "[[],{}]", '""', "0", "-0", "1e3", "1.5E-7", "123456789012345678901", "0.1", "-1.25", "true", "null", ' [ 1 , 2 ] ',
  '{"a":{"b":{"c":[1,[2,[3]]]}},"a2":"\\u0001\\u001f\\u007f"}', '"\\ud83d"', '{"dup":1,"x":2,"dup":3}', "[1e21,1e-7,0.000001,100,1.7976931348623157e308,5e-324]",
];
const jsonTexts = JSON_TEXTS.map((text) => {
  const value = JSON.parse(text);
  return { text, compact: JSON.stringify(value), pretty: JSON.stringify(value, null, 2) };
});
const JSON_BAD = ["", "{", "[1,]", "{,}", '{"a"}', "01", "1.", ".5", "+1", "nul", "'a'", '"\n"', '"\\x"', "[1 2]", "1 2", "{\"a\":1,}", "NaN", "undefined", "-", "﻿1"];
const jsonBad = JSON_BAD.filter((text) => {
  try {
    JSON.parse(text);
    return false;
  } catch {
    return true;
  }
});
if (jsonBad.length !== JSON_BAD.length) throw new Error("a text listed as invalid JSON parsed");

// ---- the seeded generator of the example files ---------------------------------------------------------------------
const prng = [1, 0, 4294967295, 20261124, -5, 2.75].map((seed) => {
  const g = createPrng(seed);
  const next = [];
  const int = [];
  for (let i = 0; i < 8; i++) next.push(bits(g.next()));
  for (let i = 0; i < 8; i++) int.push(g.int(1000));
  return { seed, next, int };
});

const out = {
  generatedBy: `native/tests/base/vectors/generate.mjs with Node ${process.version}`,
  unary, binary, toFixed, toRadix, parsing, strings, comparisons, collation, collationOrder, sorting, defaultSort, hashing, ordering, liveWalk,
  jsonFiles, jsonTexts, jsonBad, prng,
};
writeFileSync(join(HERE, "vectors.json"), JSON.stringify(out) + "\n");
console.log(`vectors.json: ${Object.entries(out).filter(([, v]) => Array.isArray(v)).map(([k, v]) => `${k} ${v.length}`).join(", ")}`);
