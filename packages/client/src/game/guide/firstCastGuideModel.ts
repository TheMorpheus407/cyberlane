import type { Action } from "../../keybindings.ts";
import { programAction, SLOTS_PER_LAYER } from "../hud/actionBarModel.ts";

export interface FirstCastGuideModel {
  column: number;
  key: string;
}

export function firstCastGuideModel(
  completed: boolean,
  previewSlot: number | null,
  label: (action: Action) => string,
): FirstCastGuideModel | null {
  if (completed || previewSlot === null) return null;
  return {
    column: previewSlot % SLOTS_PER_LAYER,
    // Releasing the Program key casts even if Shift is still held.
    key: label(programAction(previewSlot)).replace(/^Shift\+/, ""),
  };
}
