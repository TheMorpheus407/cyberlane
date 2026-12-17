// The oracle's own hashing: the word hasher (the same two 32-bit streams as packages/sim/src/math/hash.ts, written
// again here so that the oracle does not depend on the file it checks) and the hash of a JSON value, which is how
// views, events and commands are compared without storing them. native/oracle/hash.cpp is the same in C++.

export interface WordHasher {
  word(w: number): void;
  num(v: number): void;
  str(v: string): void;
  digest(): string;
}

export function createWordHasher(): WordHasher {
  const f64 = new Float64Array(1);
  const u32 = new Uint32Array(f64.buffer);
  let h1 = 0x811c9dc5;
  let h2 = 0x01000193;
  function word(w: number): void {
    h1 = Math.imul(h1 ^ w, 0x01000193);
    h2 = Math.imul((h2 ^ w) + 0x9e3779b9, 0x85ebca6b);
    h2 ^= h2 >>> 15;
  }
  return {
    word,
    num(v: number): void {
      f64[0] = v === 0 ? 0 : v;
      word(u32[0]);
      word(u32[1]);
    },
    str(v: string): void {
      word(v.length);
      for (let i = 0; i < v.length; i++) word(v.charCodeAt(i));
    },
    digest(): string {
      return (h1 >>> 0).toString(16).padStart(8, "0") + (h2 >>> 0).toString(16).padStart(8, "0");
    },
  };
}

// Tags of the value hash. A value is hashed as JSON would carry it: a key whose value is undefined does not exist,
// undefined in a list and a number that is not finite are null, -0 is 0. Keys are taken in the order of their
// UTF-16 code units, so the order in which a program happened to insert them plays no part.
const TAG_NULL = 0;
const TAG_FALSE = 1;
const TAG_TRUE = 2;
const TAG_NUMBER = 3;
const TAG_STRING = 4;
const TAG_ARRAY = 5;
const TAG_OBJECT = 6;

function feed(h: WordHasher, v: unknown): void {
  if (v === null || v === undefined) {
    h.word(TAG_NULL);
  } else if (typeof v === "boolean") {
    h.word(v ? TAG_TRUE : TAG_FALSE);
  } else if (typeof v === "number") {
    if (!Number.isFinite(v)) {
      h.word(TAG_NULL);
    } else {
      h.word(TAG_NUMBER);
      h.num(v);
    }
  } else if (typeof v === "string") {
    h.word(TAG_STRING);
    h.str(v);
  } else if (Array.isArray(v)) {
    h.word(TAG_ARRAY);
    h.word(v.length);
    for (let i = 0; i < v.length; i++) feed(h, v[i]);
  } else if (typeof v === "object") {
    const o = v as Record<string, unknown>;
    const keys = Object.keys(o)
      .filter((k) => o[k] !== undefined && typeof o[k] !== "function")
      .sort();
    h.word(TAG_OBJECT);
    h.word(keys.length);
    for (const k of keys) {
      h.str(k);
      feed(h, o[k]);
    }
  } else {
    throw new Error(`value hash: a ${typeof v} is not JSON data`);
  }
}

/** 16 hex digits over a JSON value. */
export function valueHash(v: unknown): string {
  const h = createWordHasher();
  feed(h, v);
  return h.digest();
}

/** First place where two JSON values differ, as a path like `self.build.programs[2].id`, or null if they are equal. */
export function firstDifference(expected: unknown, actual: unknown, path = ""): { path: string; expected: unknown; actual: unknown } | null {
  const norm = (v: unknown): unknown => (v === undefined || (typeof v === "number" && !Number.isFinite(v)) ? null : v === 0 ? 0 : v);
  const a = norm(expected);
  const b = norm(actual);
  if (Array.isArray(a) && Array.isArray(b)) {
    for (let i = 0; i < Math.min(a.length, b.length); i++) {
      const d = firstDifference(a[i], b[i], `${path}[${i}]`);
      if (d) return d;
    }
    return a.length === b.length ? null : { path: `${path}.length`, expected: a.length, actual: b.length };
  }
  if (a !== null && b !== null && typeof a === "object" && typeof b === "object" && !Array.isArray(a) && !Array.isArray(b)) {
    const ao = a as Record<string, unknown>;
    const bo = b as Record<string, unknown>;
    const keys = [...new Set(Object.keys(ao).concat(Object.keys(bo)))].sort();
    for (const k of keys) {
      const sub = path === "" ? k : `${path}.${k}`;
      // A member that only one side has is a difference even if its value is null: the hash counts members.
      if (ao[k] === undefined || bo[k] === undefined) {
        if (ao[k] === undefined && bo[k] === undefined) continue;
        return { path: sub, expected: ao[k] === undefined ? "(no such member)" : ao[k], actual: bo[k] === undefined ? "(no such member)" : bo[k] };
      }
      const d = firstDifference(ao[k], bo[k], sub);
      if (d) return d;
    }
    return null;
  }
  return Object.is(a, b) ? null : { path: path === "" ? "(the value itself)" : path, expected: a, actual: b };
}
