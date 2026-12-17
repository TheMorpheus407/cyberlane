// Where the action bar stands and what it tells its neighbours: the lower transient stack belongs to the bar (it is
// as wide and sits above it), the first-cast guide points at a slot's centre, the Program tip shows the slot under
// the pointer. Design: docs/unreal/modules/ui/hud.md, sections ActionBar.cpp, Guides.cpp (firstCast), ProgramTip.cpp.
// Browser reference: ui/hud-programs.css:1-9.
#pragma once

#include "CoreMinimal.h"
#include "Layout/SlateRect.h"

struct FCyberlaneUiContext;

namespace CyberlaneActionBar {

/** Slots of one layer, and of one group of the row. */
inline constexpr int32 Columns = 12;
inline constexpr int32 GroupSize = 6;

/** The bar's box on the viewport; wider with the Uplink's slot. */
FSlateRect BoxOf(const FCyberlaneUiContext& Context, bool bWithUplink);
/** The horizontal centre of a column's slot (0 to 11; 12 is the Uplink's) on the viewport. */
float SlotCentre(const FCyberlaneUiContext& Context, bool bWithUplink, int32 Column);
/**
 * The slot index (as in Self::programs, 24 for the Uplink's) of the filled slot under the pointer, or -1: what the
 * Program tip shows. One interface draws one bar; the bar sets it in every update and clears it when it hides.
 */
int32 HoveredSlot();

}  // namespace CyberlaneActionBar
