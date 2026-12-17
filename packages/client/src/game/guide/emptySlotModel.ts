export function emptySlotMessage(slotKey: string, canShop: boolean, shopKey: string): string {
  return canShop ? `${slotKey} empty · Buy in shop (${shopKey})` : `${slotKey} empty · Return to base to buy`;
}
