// Math.exp, Math.log, Math.log10, Math.sin and Math.cos as a standard build of V8 computes them, written in
// JavaScript: fdlibm in the form of V8's src/base/ieee754.cc, the same algorithms as native/third_party/fdlibm/fdlibm.h.
// JavaScript arithmetic rounds every operation on its own, so these give the same bits on every machine and every
// Node; Node's own functions do not (a Node built with fused multiply-add differs in the last bit, see the C++ file).
//
// The recorder (record.ts) puts them in place of Math's before a league tool runs, so that a recording is the
// reference the C++ tools are held to, wherever it was made. `install()` also fixes Math.pow for whole powers of ten
// (fit.ts: tidy) to the correctly rounded value, which is what the C library gives and what Node 22 did not for
// 10^-4 and 10^-5.
//
// The notice of the original, which its licence asks to keep:
// ====================================================
// Copyright (C) 1993-2004 by Sun Microsystems, Inc. All rights reserved.
//
// Developed at SunSoft, a Sun Microsystems, Inc. business.
// Permission to use, copy, modify, and distribute this
// software is freely granted, provided that this notice
// is preserved.
// ====================================================
//
// V8's form of these functions, which this file transcribes: Copyright 2016 the V8 project authors. All rights
// reserved. Used under V8's BSD 3-Clause licence; its conditions and disclaimer are in
// native/third_party/fdlibm/LICENSE and have to stay with this code.

const f64 = new Float64Array(1);
const u32 = new Uint32Array(f64.buffer);
// Little-endian: word 1 is the high word.
function high(x: number): number {
  f64[0] = x;
  return u32[1] | 0;
}
function low(x: number): number {
  f64[0] = x;
  return u32[0] >>> 0;
}
function words(hi: number, lo: number): number {
  u32[1] = hi >>> 0;
  u32[0] = lo >>> 0;
  return f64[0];
}

function kernelSin(x: number, y: number, iy: boolean): number {
  const half = 5.0e-1;
  const S1 = -1.66666666666666324348e-1;
  const S2 = 8.33333333332248946124e-3;
  const S3 = -1.98412698298579493134e-4;
  const S4 = 2.75573137070700676789e-6;
  const S5 = -2.50507602534068634195e-8;
  const S6 = 1.58969099521155010221e-10;
  const ix = high(x) & 0x7fffffff;
  if (ix < 0x3e400000) {
    if ((x | 0) === 0) return x;
  }
  const z = x * x;
  const v = z * x;
  const r = S2 + z * (S3 + z * (S4 + z * (S5 + z * S6)));
  if (!iy) return x + v * (S1 + z * r);
  return x - ((z * (half * y - v * r) - y) - v * S1);
}

function kernelCos(x: number, y: number): number {
  const C1 = 4.16666666666666019037e-2;
  const C2 = -1.38888888888741095749e-3;
  const C3 = 2.48015872894767294178e-5;
  const C4 = -2.75573143513906633035e-7;
  const C5 = 2.08757232129817482790e-9;
  const C6 = -1.13596475577881948265e-11;
  const ix = high(x) & 0x7fffffff;
  if (ix < 0x3e400000) {
    if ((x | 0) === 0) return 1;
  }
  const z = x * x;
  const r = z * (C1 + z * (C2 + z * (C3 + z * (C4 + z * (C5 + z * C6)))));
  if (ix < 0x3fd33333) return 1 - (0.5 * z - (z * r - x * y));
  const qx = ix > 0x3fe90000 ? 0.28125 : words(ix - 0x00200000, 0);
  const hz = 0.5 * z - qx;
  const a = 1 - qx;
  return a - (hz - (z * r - x * y));
}

const NPIO2_HW = [
  0x3ff921fb, 0x400921fb, 0x4012d97c, 0x401921fb, 0x401f6a7a, 0x4022d97c, 0x4025fdbb, 0x402921fb, 0x402c463a, 0x402f6a7a, 0x4031475c, 0x4032d97c, 0x40346b9c, 0x4035fdbb, 0x40378fdb, 0x403921fb,
  0x403ab41b, 0x403c463a, 0x403dd85a, 0x403f6a7a, 0x40407e4c, 0x4041475c, 0x4042106c, 0x4042d97c, 0x4043a28c, 0x40446b9c, 0x404534ac, 0x4045fdbb, 0x4046c6cb, 0x40478fdb, 0x404858eb, 0x404921fb,
];

/** [n, y0, y1], or null beyond 2^19 * pi / 2 (the long reduction is not written, as in the C++ file). */
function remPio2(x: number): [number, number, number] | null {
  const invpio2 = 6.36619772367581382433e-1;
  const pio2_1 = 1.57079632673412561417;
  const pio2_1t = 6.07710050650619224932e-11;
  const pio2_2 = 6.07710050630396597660e-11;
  const pio2_2t = 2.02226624879595063154e-21;
  const pio2_3 = 2.02226624871116645580e-21;
  const pio2_3t = 8.47842766036889956997e-32;
  const hx = high(x);
  const ix = hx & 0x7fffffff;
  if (ix <= 0x3fe921fb) return [0, x, 0];
  if (ix < 0x4002d97c) {
    if (hx > 0) {
      let z = x - pio2_1;
      if (ix !== 0x3ff921fb) {
        const y0 = z - pio2_1t;
        return [1, y0, (z - y0) - pio2_1t];
      }
      z -= pio2_2;
      const y0 = z - pio2_2t;
      return [1, y0, (z - y0) - pio2_2t];
    }
    let z = x + pio2_1;
    if (ix !== 0x3ff921fb) {
      const y0 = z + pio2_1t;
      return [-1, y0, (z - y0) + pio2_1t];
    }
    z += pio2_2;
    const y0 = z + pio2_2t;
    return [-1, y0, (z - y0) + pio2_2t];
  }
  if (ix <= 0x413921fb) {
    let t = Math.abs(x);
    const n = (t * invpio2 + 0.5) | 0;
    const fn = n;
    let r = t - fn * pio2_1;
    let w = fn * pio2_1t;
    let y0: number;
    if (n < 32 && ix !== NPIO2_HW[n - 1]) {
      y0 = r - w;
    } else {
      const j = ix >> 20;
      y0 = r - w;
      let i = j - ((high(y0) >> 20) & 0x7ff);
      if (i > 16) {
        t = r;
        w = fn * pio2_2;
        r = t - w;
        w = fn * pio2_2t - ((t - r) - w);
        y0 = r - w;
        i = j - ((high(y0) >> 20) & 0x7ff);
        if (i > 49) {
          t = r;
          w = fn * pio2_3;
          r = t - w;
          w = fn * pio2_3t - ((t - r) - w);
          y0 = r - w;
        }
      }
    }
    const y1 = (r - y0) - w;
    return hx < 0 ? [-n, -y0, -y1] : [n, y0, y1];
  }
  return null;
}

const NATIVE = { exp: Math.exp, log: Math.log, log10: Math.log10, sin: Math.sin, cos: Math.cos, pow: Math.pow };

export function exp(x: number): number {
  const halF = [0.5, -0.5];
  const ln2HI = [6.93147180369123816490e-1, -6.93147180369123816490e-1];
  const ln2LO = [1.90821492927058770002e-10, -1.90821492927058770002e-10];
  const invln2 = 1.44269504088896338700;
  const P1 = 1.66666666666666019037e-1;
  const P2 = -2.77777777770155933842e-3;
  const P3 = 6.61375632143793436117e-5;
  const P4 = -1.65339022054652515390e-6;
  const P5 = 4.13813679705723846039e-8;
  const twom1000 = 9.33263618503218878990e-302;
  const two1023 = 8.988465674311579539e307;
  let hx = high(x);
  const xsb = (hx >>> 31) & 1;
  hx &= 0x7fffffff;
  if (hx >= 0x40862e42) {
    if (hx >= 0x7ff00000) {
      if (((hx & 0xfffff) | low(x)) !== 0) return x + x;
      return xsb === 0 ? x : 0;
    }
    if (x > 7.09782712893383973096e2) return Infinity;
    if (x < -7.45133219101941108420e2) return 0;
  }
  let hi = 0;
  let lo = 0;
  let k = 0;
  if (hx > 0x3fd62e42) {
    if (hx < 0x3ff0a2b2) {
      if (x === 1) return 2.718281828459045;
      hi = x - ln2HI[xsb];
      lo = ln2LO[xsb];
      k = 1 - xsb - xsb;
    } else {
      k = (invln2 * x + halF[xsb]) | 0;
      hi = x - k * ln2HI[0];
      lo = k * ln2LO[0];
    }
    x = hi - lo;
  } else if (hx < 0x3e300000) {
    return 1 + x;
  }
  const t = x * x;
  const twopk = k >= -1021 ? words((0x3ff00000 + k * 1048576) | 0, 0) : words((0x3ff00000 + (k + 1000) * 1048576) | 0, 0);
  const c = x - t * (P1 + t * (P2 + t * (P3 + t * (P4 + t * P5))));
  if (k === 0) return 1 - ((x * c) / (c - 2) - x);
  const y = 1 - ((lo - (x * c) / (2 - c)) - hi);
  if (k >= -1021) {
    if (k === 1024) return y * 2 * two1023;
    return y * twopk;
  }
  return y * twopk * twom1000;
}

export function log(x: number): number {
  const ln2_hi = 6.93147180369123816490e-1;
  const ln2_lo = 1.90821492927058770002e-10;
  const Lg1 = 6.666666666666735130e-1;
  const Lg2 = 3.999999999940941908e-1;
  const Lg3 = 2.857142874366239149e-1;
  const Lg4 = 2.222219843214978396e-1;
  const Lg5 = 1.818357216161805012e-1;
  const Lg6 = 1.531383769920937332e-1;
  const Lg7 = 1.479819860511658591e-1;
  let hx = high(x);
  const lx = low(x);
  let k = 0;
  if (hx < 0x00100000) {
    if (((hx & 0x7fffffff) | lx) === 0) return -Infinity;
    if (hx < 0) return NaN;
    k -= 54;
    x *= 1.8014398509481984e16;
    hx = high(x);
  }
  if (hx >= 0x7ff00000) return x + x;
  k += (hx >> 20) - 1023;
  hx &= 0x000fffff;
  const i0 = (hx + 0x95f64) & 0x100000;
  x = words(hx | (i0 ^ 0x3ff00000), low(x));
  k += i0 >> 20;
  const f = x - 1;
  if ((0x000fffff & (2 + hx)) < 3) {
    if (f === 0) {
      if (k === 0) return 0;
      return k * ln2_hi + k * ln2_lo;
    }
    const R = f * f * (0.5 - 0.33333333333333333 * f);
    if (k === 0) return f - R;
    return k * ln2_hi - ((R - k * ln2_lo) - f);
  }
  const s = f / (2 + f);
  const dk = k;
  const z = s * s;
  let i = hx - 0x6147a;
  const w = z * z;
  const j = 0x6b851 - hx;
  const t1 = w * (Lg2 + w * (Lg4 + w * Lg6));
  const t2 = z * (Lg1 + w * (Lg3 + w * (Lg5 + w * Lg7)));
  i |= j;
  const R = t2 + t1;
  if (i > 0) {
    const hfsq = 0.5 * f * f;
    if (k === 0) return f - (hfsq - s * (hfsq + R));
    return dk * ln2_hi - ((hfsq - (s * (hfsq + R) + dk * ln2_lo)) - f);
  }
  if (k === 0) return f - s * (f - R);
  return dk * ln2_hi - ((s * (f - R) - dk * ln2_lo) - f);
}

export function log10(x: number): number {
  const ivln10 = 4.34294481903251816668e-1;
  const log10_2hi = 3.01029995663611771306e-1;
  const log10_2lo = 3.69423907715893078616e-13;
  let hx = high(x);
  let lx = low(x);
  let k = 0;
  if (hx < 0x00100000) {
    if (((hx & 0x7fffffff) | lx) === 0) return -Infinity;
    if (hx < 0) return NaN;
    k -= 54;
    x *= 1.8014398509481984e16;
    hx = high(x);
    lx = low(x);
  }
  if (hx >= 0x7ff00000) return x + x;
  if (hx === 0x3ff00000 && lx === 0) return 0;
  k += (hx >> 20) - 1023;
  const i = (k >>> 31) & 1;
  hx = (hx & 0x000fffff) | ((0x3ff - i) << 20);
  const y = k + i;
  x = words(hx, lx);
  const z = y * log10_2lo + ivln10 * log(x);
  return z + y * log10_2hi;
}

export function sin(x: number): number {
  const ix = high(x) & 0x7fffffff;
  if (ix <= 0x3fe921fb) return kernelSin(x, 0, false);
  if (ix >= 0x7ff00000) return x - x;
  const r = remPio2(x);
  if (r === null) return NATIVE.sin(x);
  const [n, y0, y1] = r;
  switch (n & 3) {
    case 0:
      return kernelSin(y0, y1, true);
    case 1:
      return kernelCos(y0, y1);
    case 2:
      return -kernelSin(y0, y1, true);
    default:
      return -kernelCos(y0, y1);
  }
}

export function cos(x: number): number {
  const ix = high(x) & 0x7fffffff;
  if (ix <= 0x3fe921fb) return kernelCos(x, 0);
  if (ix >= 0x7ff00000) return x - x;
  const r = remPio2(x);
  if (r === null) return NATIVE.cos(x);
  const [n, y0, y1] = r;
  switch (n & 3) {
    case 0:
      return kernelCos(y0, y1);
    case 1:
      return -kernelSin(y0, y1, true);
    case 2:
      return -kernelCos(y0, y1);
    default:
      return kernelSin(y0, y1, true);
  }
}

/** Math.pow with a whole power of ten exact to the last bit (the decimal literal is correctly rounded). */
export function pow(x: number, y: number): number {
  if (x === 10 && Number.isInteger(y) && Math.abs(y) <= 300) return Number(`1e${y}`);
  return NATIVE.pow(x, y);
}

/** Puts these in place of Math's in this process. */
export function install(): void {
  Math.exp = exp;
  Math.log = log;
  Math.log10 = log10;
  Math.sin = sin;
  Math.cos = cos;
  Math.pow = pow;
}

/** The functions of the Node this runs on, before `install()`: for the comparison in vectors.ts. */
export const native = NATIVE;
