// Encoding: JSON text, one message per WebSocket frame. A compact binary form can replace this later behind the
// same types (docs/architecture.md, section 7).
#pragma once

#include <string>

#include "base/base.h"
#include "protocol/messages.h"

namespace cl::protocol {

std::string encodeMessage(base::Union<ServerMessage, ClientMessage> msg);

/** Client side. The server is trusted for content, but a frame that is not a message object is dropped. */
base::Null<base::Json> decodeServerMessage(std::string text);

/** Tick at which a command accepted into window `w` takes effect. */
double effectTick(double w, double windowTicks);

}  // namespace cl::protocol
