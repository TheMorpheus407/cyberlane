// exp, log, log10, sin and cos as JavaScript computes them: the algorithms of fdlibm in the form V8 uses them
// (src/base/ieee754.cc), evaluated without fused multiply-add like everything in native/ (-ffp-contract=off).
//
// Why: the league's tools call Math.exp, Math.log, Math.log10, Math.sin and Math.cos, and the C library's versions
// differ from V8's in the last bit for 3 to 10 % of the arguments (glibc 2.44 against Node, measured 2026-11-24).
// These give V8's bits: checked against Node v22 (a standard build) on 1.4 million arguments in the ranges the
// league uses, without a single difference (native/tests/league/jsmath.test.cpp holds a sample, port/league/README.md
// says how the table is made). A Node built for processors with fused multiply-add (the package of a distribution
// that compiles for x86-64-v3) differs from both in the last bit for 0.1 to 0.6 % of the arguments; that build is no
// reference.
//
// Arguments of sin and cos beyond 2^19 * pi / 2 (about 823550) need fdlibm's long reduction, which is not written
// here: there these call the C library. Nothing in the league comes near it.
//
// Header only, nothing to build. The notice of the original, which its licence asks to keep:
//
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
// reserved. Used under V8's BSD 3-Clause licence; its conditions and disclaimer are in the file LICENSE beside this
// one and have to stay with this code.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace cl::fdlibm {

namespace detail {

inline std::uint32_t highWord(double x) noexcept {
  std::uint64_t bits = 0;
  std::memcpy(&bits, &x, sizeof bits);
  return static_cast<std::uint32_t>(bits >> 32);
}

inline std::uint32_t lowWord(double x) noexcept {
  std::uint64_t bits = 0;
  std::memcpy(&bits, &x, sizeof bits);
  return static_cast<std::uint32_t>(bits);
}

inline double fromWords(std::uint32_t high, std::uint32_t low) noexcept {
  const std::uint64_t bits = (static_cast<std::uint64_t>(high) << 32) | low;
  double x = 0;
  std::memcpy(&x, &bits, sizeof x);
  return x;
}

inline std::int32_t signedHigh(double x) noexcept {
  return static_cast<std::int32_t>(highWord(x));
}

/** sin on [-pi/4, pi/4]; y is the tail of x, iy says whether it is used. */
inline double kernelSin(double x, double y, bool iy) noexcept {
  constexpr double half = 5.00000000000000000000e-01;
  constexpr double S1 = -1.66666666666666324348e-01;
  constexpr double S2 = 8.33333333332248946124e-03;
  constexpr double S3 = -1.98412698298579493134e-04;
  constexpr double S4 = 2.75573137070700676789e-06;
  constexpr double S5 = -2.50507602534068634195e-08;
  constexpr double S6 = 1.58969099521155010221e-10;
  const std::int32_t ix = signedHigh(x) & 0x7fffffff;
  if (ix < 0x3e400000) {  // |x| < 2^-27
    if (static_cast<std::int32_t>(x) == 0) return x;
  }
  const double z = x * x;
  const double v = z * x;
  const double r = S2 + z * (S3 + z * (S4 + z * (S5 + z * S6)));
  if (!iy) return x + v * (S1 + z * r);
  return x - ((z * (half * y - v * r) - y) - v * S1);
}

/** cos on [-pi/4, pi/4]; y is the tail of x. */
inline double kernelCos(double x, double y) noexcept {
  constexpr double one = 1.0;
  constexpr double C1 = 4.16666666666666019037e-02;
  constexpr double C2 = -1.38888888888741095749e-03;
  constexpr double C3 = 2.48015872894767294178e-05;
  constexpr double C4 = -2.75573143513906633035e-07;
  constexpr double C5 = 2.08757232129817482790e-09;
  constexpr double C6 = -1.13596475577881948265e-11;
  const std::int32_t ix = signedHigh(x) & 0x7fffffff;
  if (ix < 0x3e400000) {  // |x| < 2^-27
    if (static_cast<std::int32_t>(x) == 0) return one;
  }
  const double z = x * x;
  const double r = z * (C1 + z * (C2 + z * (C3 + z * (C4 + z * (C5 + z * C6)))));
  if (ix < 0x3FD33333) return one - (0.5 * z - (z * r - x * y));  // |x| < 0.3
  double qx = 0;
  if (ix > 0x3fe90000) {  // |x| > 0.78125
    qx = 0.28125;
  } else {
    qx = fromWords(static_cast<std::uint32_t>(ix - 0x00200000), 0);  // x / 4
  }
  const double hz = 0.5 * z - qx;
  const double a = one - qx;
  return a - (hz - (z * r - x * y));
}

/** High words of n * pi / 2 for n = 1 .. 32: where the quick reduction might cancel. */
inline constexpr std::int32_t NPIO2_HW[32] = {
    0x3FF921FB, 0x400921FB, 0x4012D97C, 0x401921FB, 0x401F6A7A, 0x4022D97C, 0x4025FDBB, 0x402921FB, 0x402C463A, 0x402F6A7A, 0x4031475C,
    0x4032D97C, 0x40346B9C, 0x4035FDBB, 0x40378FDB, 0x403921FB, 0x403AB41B, 0x403C463A, 0x403DD85A, 0x403F6A7A, 0x40407E4C, 0x4041475C,
    0x4042106C, 0x4042D97C, 0x4043A28C, 0x40446B9C, 0x404534AC, 0x4045FDBB, 0x4046C6CB, 0x40478FDB, 0x404858EB, 0x404921FB,
};

struct Reduced {
  std::int32_t n;
  double y0;
  double y1;
  /** False beyond 2^19 * pi / 2, where fdlibm's long reduction would be needed. */
  bool done;
};

/** x = n * pi / 2 + (y0 + y1) with |y0 + y1| <= pi / 4. */
inline Reduced remPio2(double x) noexcept {
  constexpr double half = 5.00000000000000000000e-01;
  constexpr double invpio2 = 6.36619772367581382433e-01;
  constexpr double pio2_1 = 1.57079632673412561417e+00;
  constexpr double pio2_1t = 6.07710050650619224932e-11;
  constexpr double pio2_2 = 6.07710050630396597660e-11;
  constexpr double pio2_2t = 2.02226624879595063154e-21;
  constexpr double pio2_3 = 2.02226624871116645580e-21;
  constexpr double pio2_3t = 8.47842766036889956997e-32;
  const std::int32_t hx = signedHigh(x);
  const std::int32_t ix = hx & 0x7fffffff;
  if (ix <= 0x3fe921fb) return {0, x, 0, true};  // |x| <= pi / 4
  if (ix < 0x4002d97c) {                         // |x| < 3 pi / 4: n is 1 or -1
    if (hx > 0) {
      double z = x - pio2_1;
      if (ix != 0x3ff921fb) {
        const double y0 = z - pio2_1t;
        return {1, y0, (z - y0) - pio2_1t, true};
      }
      z -= pio2_2;  // near pi / 2: 33 + 33 + 53 bits of pi
      const double y0 = z - pio2_2t;
      return {1, y0, (z - y0) - pio2_2t, true};
    }
    double z = x + pio2_1;
    if (ix != 0x3ff921fb) {
      const double y0 = z + pio2_1t;
      return {-1, y0, (z - y0) + pio2_1t, true};
    }
    z += pio2_2;
    const double y0 = z + pio2_2t;
    return {-1, y0, (z - y0) + pio2_2t, true};
  }
  if (ix <= 0x413921fb) {  // |x| <= 2^19 * pi / 2
    double t = std::fabs(x);
    const auto n = static_cast<std::int32_t>(t * invpio2 + half);
    const auto fn = static_cast<double>(n);
    double r = t - fn * pio2_1;
    double w = fn * pio2_1t;  // the first round is good to 85 bits
    double y0 = 0;
    if (n < 32 && ix != NPIO2_HW[n - 1]) {
      y0 = r - w;  // no cancellation
    } else {
      const std::int32_t j = ix >> 20;
      y0 = r - w;
      std::int32_t i = j - ((signedHigh(y0) >> 20) & 0x7ff);
      if (i > 16) {  // a second round, good to 118 bits
        t = r;
        w = fn * pio2_2;
        r = t - w;
        w = fn * pio2_2t - ((t - r) - w);
        y0 = r - w;
        i = j - ((signedHigh(y0) >> 20) & 0x7ff);
        if (i > 49) {  // a third, 151 bits
          t = r;
          w = fn * pio2_3;
          r = t - w;
          w = fn * pio2_3t - ((t - r) - w);
          y0 = r - w;
        }
      }
    }
    const double y1 = (r - y0) - w;
    if (hx < 0) return {-n, -y0, -y1, true};
    return {n, y0, y1, true};
  }
  return {0, 0, 0, false};
}

}  // namespace detail

inline double exp(double x) noexcept {
  constexpr double one = 1.0;
  constexpr double halF[2] = {0.5, -0.5};
  constexpr double o_threshold = 7.09782712893383973096e+02;
  constexpr double u_threshold = -7.45133219101941108420e+02;
  constexpr double ln2HI[2] = {6.93147180369123816490e-01, -6.93147180369123816490e-01};
  constexpr double ln2LO[2] = {1.90821492927058770002e-10, -1.90821492927058770002e-10};
  constexpr double invln2 = 1.44269504088896338700e+00;
  constexpr double P1 = 1.66666666666666019037e-01;
  constexpr double P2 = -2.77777777770155933842e-03;
  constexpr double P3 = 6.61375632143793436117e-05;
  constexpr double P4 = -1.65339022054652515390e-06;
  constexpr double P5 = 4.13813679705723846039e-08;
  constexpr double E = 2.718281828459045;
  constexpr double twom1000 = 9.33263618503218878990e-302;  // 2^-1000
  constexpr double two1023 = 8.988465674311579539e307;      // 2^1023
  std::uint32_t hx = detail::highWord(x);
  const auto xsb = static_cast<std::int32_t>((hx >> 31) & 1);
  hx &= 0x7fffffff;        // high word of |x|
  if (hx >= 0x40862E42) {  // |x| >= 709.78...
    if (hx >= 0x7ff00000) {
      if (((hx & 0xfffff) | detail::lowWord(x)) != 0) return x + x;  // NaN
      return xsb == 0 ? x : 0.0;                                     // exp(+-inf) = inf, 0
    }
    if (x > o_threshold) return std::numeric_limits<double>::infinity();
    if (x < u_threshold) return 0.0;
  }
  double hi = 0;
  double lo = 0;
  std::int32_t k = 0;
  if (hx > 0x3fd62e42) {       // |x| > 0.5 ln2
    if (hx < 0x3FF0A2B2) {     // and |x| < 1.5 ln2
      if (x == 1.0) return E;  // V8 returns e itself here: the computation below gets its last bit wrong
      hi = x - ln2HI[xsb];
      lo = ln2LO[xsb];
      k = 1 - xsb - xsb;
    } else {
      k = static_cast<std::int32_t>(invln2 * x + halF[xsb]);
      const auto t = static_cast<double>(k);
      hi = x - t * ln2HI[0];  // t * ln2HI is exact here
      lo = t * ln2LO[0];
    }
    x = hi - lo;
  } else if (hx < 0x3e300000) {  // |x| < 2^-28
    return one + x;
  } else {
    k = 0;
  }
  // x is now in the primary range
  const double t = x * x;
  double twopk = 0;
  if (k >= -1021) {
    twopk = detail::fromWords(static_cast<std::uint32_t>(0x3ff00000 + (k * (1 << 20))), 0);
  } else {
    twopk = detail::fromWords(static_cast<std::uint32_t>(0x3ff00000 + ((k + 1000) * (1 << 20))), 0);
  }
  const double c = x - t * (P1 + t * (P2 + t * (P3 + t * (P4 + t * P5))));
  if (k == 0) return one - ((x * c) / (c - 2.0) - x);
  const double y = one - ((lo - (x * c) / (2.0 - c)) - hi);
  if (k >= -1021) {
    if (k == 1024) return y * 2.0 * two1023;
    return y * twopk;
  }
  return y * twopk * twom1000;
}

inline double log(double x) noexcept {
  constexpr double ln2_hi = 6.93147180369123816490e-01;
  constexpr double ln2_lo = 1.90821492927058770002e-10;
  constexpr double two54 = 1.80143985094819840000e+16;
  constexpr double Lg1 = 6.666666666666735130e-01;
  constexpr double Lg2 = 3.999999999940941908e-01;
  constexpr double Lg3 = 2.857142874366239149e-01;
  constexpr double Lg4 = 2.222219843214978396e-01;
  constexpr double Lg5 = 1.818357216161805012e-01;
  constexpr double Lg6 = 1.531383769920937332e-01;
  constexpr double Lg7 = 1.479819860511658591e-01;
  std::int32_t hx = detail::signedHigh(x);
  const std::uint32_t lx = detail::lowWord(x);
  std::int32_t k = 0;
  if (hx < 0x00100000) {  // x < 2^-1022
    if (((static_cast<std::uint32_t>(hx) & 0x7fffffff) | lx) == 0) return -std::numeric_limits<double>::infinity();
    if (hx < 0) return std::numeric_limits<double>::quiet_NaN();
    k -= 54;
    x *= two54;  // a subnormal number: scale it up
    hx = detail::signedHigh(x);
  }
  if (hx >= 0x7ff00000) return x + x;
  k += (hx >> 20) - 1023;
  hx &= 0x000fffff;
  const std::int32_t i0 = (hx + 0x95f64) & 0x100000;
  x = detail::fromWords(static_cast<std::uint32_t>(hx | (i0 ^ 0x3ff00000)), detail::lowWord(x));  // x or x / 2
  k += (i0 >> 20);
  const double f = x - 1.0;
  if ((0x000fffff & (2 + hx)) < 3) {  // |f| < 2^-20
    if (f == 0.0) {
      if (k == 0) return 0.0;
      const auto dk = static_cast<double>(k);
      return dk * ln2_hi + dk * ln2_lo;
    }
    const double R = f * f * (0.5 - 0.33333333333333333 * f);
    if (k == 0) return f - R;
    const auto dk = static_cast<double>(k);
    return dk * ln2_hi - ((R - dk * ln2_lo) - f);
  }
  const double s = f / (2.0 + f);
  const auto dk = static_cast<double>(k);
  const double z = s * s;
  std::int32_t i = hx - 0x6147a;
  const double w = z * z;
  const std::int32_t j = 0x6b851 - hx;
  const double t1 = w * (Lg2 + w * (Lg4 + w * Lg6));
  const double t2 = z * (Lg1 + w * (Lg3 + w * (Lg5 + w * Lg7)));
  i |= j;
  const double R = t2 + t1;
  if (i > 0) {
    const double hfsq = 0.5 * f * f;
    if (k == 0) return f - (hfsq - s * (hfsq + R));
    return dk * ln2_hi - ((hfsq - (s * (hfsq + R) + dk * ln2_lo)) - f);
  }
  if (k == 0) return f - s * (f - R);
  return dk * ln2_hi - ((s * (f - R) - dk * ln2_lo) - f);
}

inline double log10(double x) noexcept {
  constexpr double two54 = 1.80143985094819840000e+16;
  constexpr double ivln10 = 4.34294481903251816668e-01;
  constexpr double log10_2hi = 3.01029995663611771306e-01;
  constexpr double log10_2lo = 3.69423907715893078616e-13;
  std::int32_t hx = detail::signedHigh(x);
  std::uint32_t lx = detail::lowWord(x);
  std::int32_t k = 0;
  if (hx < 0x00100000) {  // x < 2^-1022
    if (((static_cast<std::uint32_t>(hx) & 0x7fffffff) | lx) == 0) return -std::numeric_limits<double>::infinity();
    if (hx < 0) return std::numeric_limits<double>::quiet_NaN();
    k -= 54;
    x *= two54;  // a subnormal number: scale it up
    hx = detail::signedHigh(x);
    lx = detail::lowWord(x);
  }
  if (hx >= 0x7ff00000) return x + x;
  if (hx == 0x3ff00000 && lx == 0) return 0;  // log10(1) = +0
  k += (hx >> 20) - 1023;
  const auto i = static_cast<std::int32_t>((static_cast<std::uint32_t>(k) & 0x80000000) >> 31);
  hx = (hx & 0x000fffff) | ((0x3ff - i) * (1 << 20));
  const auto y = static_cast<double>(k + i);
  x = detail::fromWords(static_cast<std::uint32_t>(hx), lx);
  const double z = y * log10_2lo + ivln10 * fdlibm::log(x);
  return z + y * log10_2hi;
}

inline double sin(double x) noexcept {
  const std::int32_t ix = detail::signedHigh(x) & 0x7fffffff;
  if (ix <= 0x3fe921fb) return detail::kernelSin(x, 0.0, false);          // |x| <= pi / 4
  if (ix >= 0x7ff00000) return std::numeric_limits<double>::quiet_NaN();  // inf and NaN
  const detail::Reduced r = detail::remPio2(x);
  if (!r.done) return std::sin(x);
  switch (r.n & 3) {
    case 0:
      return detail::kernelSin(r.y0, r.y1, true);
    case 1:
      return detail::kernelCos(r.y0, r.y1);
    case 2:
      return -detail::kernelSin(r.y0, r.y1, true);
    default:
      return -detail::kernelCos(r.y0, r.y1);
  }
}

inline double cos(double x) noexcept {
  const std::int32_t ix = detail::signedHigh(x) & 0x7fffffff;
  if (ix <= 0x3fe921fb) return detail::kernelCos(x, 0.0);                 // |x| <= pi / 4
  if (ix >= 0x7ff00000) return std::numeric_limits<double>::quiet_NaN();  // inf and NaN
  const detail::Reduced r = detail::remPio2(x);
  if (!r.done) return std::cos(x);
  switch (r.n & 3) {
    case 0:
      return detail::kernelCos(r.y0, r.y1);
    case 1:
      return -detail::kernelSin(r.y0, r.y1, true);
    case 2:
      return -detail::kernelCos(r.y0, r.y1);
    default:
      return detail::kernelSin(r.y0, r.y1, true);
  }
}

}  // namespace cl::fdlibm
