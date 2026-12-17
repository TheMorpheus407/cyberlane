// Encoding: JSON text, one message per WebSocket frame. A compact binary form can replace this later behind the
// same types (docs/architecture.md, section 7).
#include "protocol/codec.h"
#include "protocol/snapshot.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"

namespace cl::protocol {

std::string encodeMessage(base::Union<ServerMessage, ClientMessage> msg) {
  return msg.visit([](auto message) { return base::stringify(*message); });
}

/** Client side. The server is trusted for content, but a frame that is not a message object is dropped. */
base::Null<base::Json> decodeServerMessage(std::string text) {
  try {
    const base::Json v = base::Json::parse(text);
    if (v.typeOf() != "object" || v.isNull() || v["t"].typeOf() != "string") return base::none;
    return v;
  } catch (...) {
    return base::none;
  }
}

/** Tick at which a command accepted into window `w` takes effect. */
double effectTick(double w, double windowTicks) {
  return (w + 1) * windowTicks;
}

}  // namespace cl::protocol
