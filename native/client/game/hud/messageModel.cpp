#include "client/game/hud/messageModel.h"

namespace cl::client {

base::Ref<HudMessage> showMessage(base::Null<base::Ref<HudMessage>> current, decltype(HudMessage::text) text, double now, double duration,
                                  double priority) {
  if (current && now < current->until && current->priority > priority) return *current;
  return base::make<HudMessage>({.text = text, .until = now + duration, .priority = priority});
}

std::string visibleMessage(base::Null<base::Ref<HudMessage>> message, double now) {
  if (!message || now >= message->until) return "";
  return std::holds_alternative<base::Fn<std::string()>>(message->text) ? std::get<base::Fn<std::string()>>(message->text)()
                                                                        : std::get<std::string>(message->text);
}

}  // namespace cl::client
