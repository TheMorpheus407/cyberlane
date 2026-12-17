// One slot of the action bar: its icon, overlays and states. Part of ActionBar (no registrant): the bar keeps one of
// these per column, hands it the view's slot in its update and has it paint into the slot's square.
// Design: docs/unreal/modules/ui/hud.md, section ProgramSlot.cpp. Browser reference: game/hud/programBar.ts:6-135,
// ui/hud-programs.css:23-70.
#pragma once

#include "CoreMinimal.h"
#include "HudElement.h"
#include "client/view/self.h"

/** What a slot shows, copied from the view. */
class FCyberlaneProgramSlot {
public:
  /** The view's slot of this column, or null for a column the view does not list (drawn empty, without a key). */
  void Take(const cl::view::ProgramSlot* Slot, const cl::view::Frame& Frame);
  /** Paints the slot into the square; bHovered while the pointer is over it. */
  void Draw(const CyberlaneHudPaint::FSurface& Canvas, const FSlateRect& Square, bool bHovered) const;

  /** How many layers Draw uses above the canvas's (it leaves the canvas's layer as it found it, so that the slots of a row share theirs). */
  static constexpr int32 Layers = 9;

  /** A Program stands in the slot (an empty slot takes no pointer). */
  bool IsFilled() const { return bFilled; }
  /** The slot's index for ProgramDown (24 for the Uplink's). */
  int32 Index() const { return SlotIndex; }

private:
  FCyberlaneHudText Key, Cost, ChargeTime, Icon, Tint;
  CyberlaneProgramIcon::FTile Tile;
  FString Charges, LockText, Stage;
  int32 SlotIndex = -1;
  /** Share of the clock wipe that is clear; negative while every charge is there (no wipe). */
  float Recharge = -1.f;
  /** Share of the recast stage's time that is left. */
  float StageLeft = 0.f;
  int32 ShownCharges = -1, ShownStage = -1, ShownStages = -1, ShownStageTenths = -1;
  bool bFilled = false;
  bool bUplink = false;
  bool bLocked = false;
  bool bNoCharge = false;
  bool bLit = false;     // aiming or flashing
  bool bRecast = false;
  bool bOn = false;
};
