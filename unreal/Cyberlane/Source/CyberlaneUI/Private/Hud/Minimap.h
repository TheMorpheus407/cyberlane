// Where the minimap's frame stands: the script chip sits in the same dock, above it.
// Design: docs/unreal/modules/ui/hud.md, sections Minimap.cpp and ScriptChip.cpp. Browser reference: ui/hud.css:216-226.
#pragma once

#include "CoreMinimal.h"
#include "Layout/SlateRect.h"

struct FCyberlaneUiContext;

namespace CyberlaneMinimap {

/** The gap between the map's frame and what the dock stacks above it, in HUD units. */
inline constexpr float DockGap = 5.f;

/** The map frame's box on the viewport for the frame's map (the context holds the frame); empty without a map. */
FSlateRect FrameBox(const FCyberlaneUiContext& Context);

}  // namespace CyberlaneMinimap
