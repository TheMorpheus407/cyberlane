// State hashing. Two independent 32-bit FNV-1a style streams over the exact bit patterns of the numbers fed in,
// so that two worlds hash equal only if they are bit-identical in everything that was fed.

export interface Hasher {
  num(v: number): void;
  int(v: number): void;
  bool(v: boolean): void;
  str(v: string): void;
  digest(): string;
}

export function createHasher(): Hasher {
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
    num(v: number): void {
      // Normalise -0 to 0; both behave identically in the rules.
      f64[0] = v === 0 ? 0 : v;
      word(u32[0]);
      word(u32[1]);
    },
    int(v: number): void {
      word(v | 0);
    },
    bool(v: boolean): void {
      word(v ? 1 : 0);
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
