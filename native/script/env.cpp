// The few platform objects the host needs (env.h). The decoder replaces what is not UTF-8 as the WHATWG decoder that
// TextDecoder implements does: every maximal part of a broken sequence becomes one U+FFFD.
#include "script/env.h"

#include <cstdint>

namespace cl::script {

namespace {

void appendReplacement(std::string& out) {
  out += "\xEF\xBF\xBD";
}

class Utf8EncoderObject : public Encoder {
 public:
  base::Uint8Array encode(const std::string& text) override {
    const base::Uint8Array out(static_cast<double>(text.size()));
    double i = 0;
    for (const char c : text) out.set(i++, static_cast<unsigned char>(c));
    return out;
  }
};

class Utf8DecoderObject : public Decoder {
 public:
  std::string decode(base::Uint8Array bytes) override {
    std::string raw;
    raw.reserve(static_cast<std::size_t>(bytes.length()));
    for (const double b : bytes) raw.push_back(static_cast<char>(static_cast<unsigned char>(b)));
    return decodeUtf8Lossy(raw);
  }
};

}  // namespace

base::Ref<Encoder> utf8Encoder() {
  static thread_local const base::Ref<Encoder> value = base::create<Utf8EncoderObject>();
  return value;
}

base::Ref<Decoder> utf8Decoder() {
  static thread_local const base::Ref<Decoder> value = base::create<Utf8DecoderObject>();
  return value;
}

double nowMs() {
  return base::nowMs();
}

std::string decodeUtf8Lossy(const std::string& bytes) {
  std::string out;
  out.reserve(bytes.size());
  const std::size_t n = bytes.size();
  std::size_t i = 0;
  while (i < n) {
    const auto c = static_cast<unsigned char>(bytes[i]);
    if (c < 0x80) {
      out.push_back(static_cast<char>(c));
      i++;
      continue;
    }
    std::size_t need = 0;
    unsigned char lower = 0x80;
    unsigned char upper = 0xBF;
    if (c >= 0xC2 && c <= 0xDF) {
      need = 1;
    } else if (c >= 0xE0 && c <= 0xEF) {
      need = 2;
      if (c == 0xE0) lower = 0xA0;
      if (c == 0xED) upper = 0x9F;
    } else if (c >= 0xF0 && c <= 0xF4) {
      need = 3;
      if (c == 0xF0) lower = 0x90;
      if (c == 0xF4) upper = 0x8F;
    } else {
      appendReplacement(out);
      i++;
      continue;
    }
    std::size_t k = 1;
    for (; k <= need; k++) {
      if (i + k >= n) break;
      const auto d = static_cast<unsigned char>(bytes[i + k]);
      const unsigned char lo = k == 1 ? lower : 0x80;
      const unsigned char hi = k == 1 ? upper : 0xBF;
      if (d < lo || d > hi) break;
    }
    if (k <= need) {
      // A broken sequence: its valid start is replaced by one character; the byte that broke it is read again.
      appendReplacement(out);
      i += k;
      continue;
    }
    out.append(bytes, i, need + 1);
    i += need + 1;
  }
  return out;
}

}  // namespace cl::script
