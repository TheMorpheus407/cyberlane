// SHA-256 over bytes, synchronous and without platform APIs, so that locking a script package gives the same
// hash in Node, in a browser and in a worker. Written from the standard (FIPS 180-4).

#include "script/sha256.h"

namespace cl::script {

static base::Uint32Array K();
static double rotr(double x, double n);

static base::Uint32Array K() {
  static thread_local const base::Uint32Array value = base::Uint32Array::from(base::Array<double>{
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
      0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
      0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
      0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
      0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
      0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
  });
  return value;
}

static double rotr(double x, double n) {
  return base::bitOr(base::ushr(x, n), base::shl(x, 32 - n));
}

/** SHA-256 of `data` as 64 lower-case hex digits. */
std::string sha256Hex(base::Uint8Array data) {
  const base::Uint32Array h =
      base::Uint32Array::from(base::Array<double>{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19});
  const double bitLength = data.length() * 8;
  // Padding: 0x80, zeros, then the length in bits as 64 bits big-endian.
  const base::Uint8Array padded(base::shl(base::shr(data.length() + 9 + 63, 6), 6));
  for (double i = 0; i < data.length(); i++) padded.set(i, data[i]);
  padded.set(data.length(), 0x80);
  const base::Uint8Array view = padded;
  for (double i = 0; i < 4; i++) {
    view.set(padded.length() - 8 + i, base::ushr(base::floor(bitLength / 0x100000000), (3 - i) * 8));
  }
  for (double i = 0; i < 4; i++) {
    view.set(padded.length() - 4 + i, base::ushr(base::ushr(bitLength, 0), (3 - i) * 8));
  }
  const base::Uint32Array w(64);
  for (double off = 0; off < padded.length(); off += 64) {
    for (double i = 0; i < 16; i++) {
      const double offset = off + i * 4;
      w.set(i, ((view[offset] * 256 + view[offset + 1]) * 256 + view[offset + 2]) * 256 + view[offset + 3]);
    }
    for (double i = 16; i < 64; i++) {
      const double s0 = base::bitXor(base::bitXor(rotr(w[i - 15], 7), rotr(w[i - 15], 18)), base::ushr(w[i - 15], 3));
      const double s1 = base::bitXor(base::bitXor(rotr(w[i - 2], 17), rotr(w[i - 2], 19)), base::ushr(w[i - 2], 10));
      w.set(i, base::bitOr(w[i - 16] + s0 + w[i - 7] + s1, 0));
    }
    double a = h[0];
    double b = h[1];
    double c = h[2];
    double d = h[3];
    double e = h[4];
    double f = h[5];
    double g = h[6];
    double hh = h[7];
    for (double i = 0; i < 64; i++) {
      const double s1 = base::bitXor(base::bitXor(rotr(e, 6), rotr(e, 11)), rotr(e, 25));
      const double ch = base::bitXor(base::bitAnd(e, f), base::bitAnd(base::bitNot(e), g));
      const double t1 = base::bitOr(hh + s1 + ch + K()[i] + w[i], 0);
      const double s0 = base::bitXor(base::bitXor(rotr(a, 2), rotr(a, 13)), rotr(a, 22));
      const double maj = base::bitXor(base::bitXor(base::bitAnd(a, b), base::bitAnd(a, c)), base::bitAnd(b, c));
      const double t2 = base::bitOr(s0 + maj, 0);
      hh = g;
      g = f;
      f = e;
      e = base::bitOr(d + t1, 0);
      d = c;
      c = b;
      b = a;
      a = base::bitOr(t1 + t2, 0);
    }
    h.set(0, base::bitOr(h[0] + a, 0));
    h.set(1, base::bitOr(h[1] + b, 0));
    h.set(2, base::bitOr(h[2] + c, 0));
    h.set(3, base::bitOr(h[3] + d, 0));
    h.set(4, base::bitOr(h[4] + e, 0));
    h.set(5, base::bitOr(h[5] + f, 0));
    h.set(6, base::bitOr(h[6] + g, 0));
    h.set(7, base::bitOr(h[7] + hh, 0));
  }
  std::string out = "";
  for (double i = 0; i < 8; i++) out += base::padStart(base::toString(base::ushr(h[i], 0), 16), 8, "0");
  return out;
}

}  // namespace cl::script
