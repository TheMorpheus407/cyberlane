#include "client/game/guide/emptySlotModel.h"

namespace cl::client {

std::string emptySlotMessage(std::string slotKey, bool canShop, std::string shopKey) {
  return canShop ? base::cat(slotKey, " empty · Buy in shop (", shopKey, ")") : base::cat(slotKey, " empty · Return to base to buy");
}

}  // namespace cl::client
