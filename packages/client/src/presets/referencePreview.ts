// The shop a build order is made and checked against outside a match: the shipped content with the human
// command window. A match charges its own prices; an order carries none.
import type { BalanceData, Preview } from "@cyberlane/sim";
import { createPreview, DEFAULT_PRICING } from "@cyberlane/sim";
import balance from "../../../../content/balance.json" with { type: "json" };

const REFERENCE_WINDOW_TICKS = 8;
const REFERENCE_TEAM_SIZE = 4;

export const REFERENCE_BALANCE = balance as unknown as BalanceData;

export function referencePreview(): Preview {
  return createPreview(REFERENCE_BALANCE, DEFAULT_PRICING, REFERENCE_WINDOW_TICKS, REFERENCE_TEAM_SIZE);
}
