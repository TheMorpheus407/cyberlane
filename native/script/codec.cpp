// The byte format in which the host hands data to the Lua state (codec.h). Written by hand: the bytes of a double and
// of the little-endian integers are platform work, which the guide has no rule for.
#include "script/codec.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace cl::script {

/** Texts longer than this inside "any" values are sent in place instead of being interned. */
constexpr double INTERN_MAX_CHARS = 64;
/** The interning table is started anew before it could outgrow 16 bits. */
constexpr double INTERN_RESET_AT = 60000;

Writer::Writer(double size) : bytes(size) {}

void Writer::reset() {
  pos = 0;
}

void Writer::need(double n) {
  if (pos + n <= bytes.length()) return;
  double size = bytes.length() * 2;
  while (size < pos + n) size *= 2;
  const base::Uint8Array next(size);
  for (double i = 0; i < pos; i++) next.set(i, bytes[i]);
  bytes = next;
}

void Writer::u8(double v) {
  bytes.set(pos, v);
  pos += 1;
}

void Writer::u16(double v) {
  const auto n = static_cast<std::uint32_t>(base::toUint32(v));
  bytes.set(pos, n & 0xff);
  bytes.set(pos + 1, (n >> 8) & 0xff);
  pos += 2;
}

void Writer::u32(double v) {
  const auto n = static_cast<std::uint32_t>(base::toUint32(v));
  for (std::uint32_t k = 0; k < 4; k++) bytes.set(pos + k, (n >> (8 * k)) & 0xff);
  pos += 4;
}

void Writer::i32(double v) {
  u32(v);
}

void Writer::f64(double v) {
  std::uint64_t n = 0;
  std::memcpy(&n, &v, sizeof n);
  for (std::uint32_t k = 0; k < 8; k++) bytes.set(pos + k, static_cast<double>((n >> (8 * k)) & 0xff));
  pos += 8;
}

void Writer::text(const std::string& s, double prefix) {
  // The text is UTF-8 already; its bytes are what TextEncoder gave in TypeScript.
  const auto written = static_cast<double>(s.size());
  need(prefix + written);
  if (prefix == 2) {
    u16(written);
  } else {
    u32(written);
  }
  for (const char c : s) bytes.set(pos++, static_cast<unsigned char>(c));
}

base::Uint8Array Writer::done() {
  return bytes.slice(0, pos);
}

Interner::Interner() : header(base::create<Writer>(4096)) {}

void Interner::begin() {
  header->reset();
  fresh = 0;
  reset = false;
  if (count >= INTERN_RESET_AT) {
    index.clear();
    count = 0;
    reset = true;
  }
  // Reset flag and the number of new texts, filled in by `finish`.
  header->need(3);
  header->pos = 3;
}

double Interner::id(const std::string& text) {
  const auto known = index.get(text);
  if (known.has()) return *known;
  const double id = ++count;
  index.set(text, id);
  header->text(base::length(text) > 20000 ? base::slice(text, 0, 20000) : text, 2);
  fresh++;
  return id;
}

base::Uint8Array Interner::finish() {
  header->bytes.set(0, reset ? 1 : 0);
  header->bytes.set(1, base::toUint32(fresh) & 0xff);
  header->bytes.set(2, (base::toUint32(fresh) / 256));
  return header->done();
}

void writeAny(base::Ref<Writer> w, base::Ref<Interner> strings, base::Json value, double depth) {
  w->need(16);
  if (value.isNullish()) {
    w->u8(TAG_NIL);
  } else if (value.isBool()) {
    w->u8(value.asBool() ? TAG_TRUE : TAG_FALSE);
  } else if (value.isNumber()) {
    const double n = value.asNumber();
    if (base::bitOr(n, 0) == n && !(n == 0 && std::signbit(n))) {
      w->u8(TAG_INT);
      w->i32(n);
    } else {
      w->u8(TAG_NUMBER);
      w->f64(n);
    }
  } else if (value.isString()) {
    const std::string s = value.asString();
    if (base::length(s) <= INTERN_MAX_CHARS) {
      w->u8(TAG_TEXT);
      w->u16(strings->id(s));
    } else {
      w->u8(TAG_LONG_TEXT);
      w->text(s, 4);
    }
  } else if ((value.isArray() || value.isObject()) && depth < 64) {
    if (value.isArray()) {
      const base::JsonArray list = value.asArray();
      w->u8(TAG_LIST);
      w->u32(list.length());
      for (const auto& v : list) writeAny(w, strings, v, depth + 1);
    } else {
      const base::JsonObject obj = value.asObject();
      double n = 0;
      for (const auto& k : obj.keys()) {
        if (!obj[k].isNullish()) n++;
      }
      w->u8(TAG_TABLE);
      w->u32(n);
      for (const auto& k : obj.keys()) {
        const base::Json v = obj[k];
        if (v.isNullish()) continue;
        w->need(4);
        w->u16(strings->id(k));
        writeAny(w, strings, v, depth + 1);
      }
    }
  } else {
    w->u8(TAG_NIL);
  }
}

}  // namespace cl::script
