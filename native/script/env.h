// The few platform objects the host needs (packages/script-host/src/env.ts). There they were taken from `globalThis`
// so that one source ran in Node, in a browser and in a Web Worker; here a text is UTF-8 already and the clock is
// base's, so what is left are the two conversions between text and bytes and the clock, under the same names:
//
//   utf8Encoder.encode(text)       utf8Encoder()->encode(text)
//   utf8Decoder.decode(bytes)      utf8Decoder()->decode(bytes)
//   nowMs()                        nowMs()
#pragma once

#include <string>

#include "base/base.h"

namespace cl::script {

class Encoder {
 public:
  virtual ~Encoder() = default;
  /** The UTF-8 bytes of a text. */
  virtual base::Uint8Array encode(const std::string& text) = 0;
};

class Decoder {
 public:
  virtual ~Decoder() = default;
  /** The text of UTF-8 bytes; bytes that are not UTF-8 become replacement characters (U+FFFD), as TextDecoder does. */
  virtual std::string decode(base::Uint8Array bytes) = 0;
};

base::Ref<Encoder> utf8Encoder();
/** Lossy on purpose: a script may hand over bytes that are not UTF-8; they become replacement characters. */
base::Ref<Decoder> utf8Decoder();

/** Milliseconds from a monotonic clock, for measurements only. Never used for a decision that shapes play. */
double nowMs();

/** `utf8Decoder().decode` on bytes held in a string (the Lua side's texts). */
std::string decodeUtf8Lossy(const std::string& bytes);

}  // namespace cl::script
