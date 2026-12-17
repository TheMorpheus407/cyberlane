// The draw order of everything the effect runtime draws, as one number on one scale. The sheets give a pool's order
// with two decimals (seals 6.45, shared particles 7, ghosts 8.4, socket trails 8.74, sparks 9.2: fx/shared.md,
// "Shapes.{h,cpp} and the manager's sixteen pools"); the engine sorts translucent primitives by an integer priority.
#pragma once

#include "CoreMinimal.h"

/** A sheet's order as a component's translucency sort priority: lower is drawn first. */
inline int32 CyberlaneFxSortPriority(float Order) {
  return FMath::RoundToInt(Order * 100.f);
}

namespace CyberlaneFxOrder {
inline constexpr float Holograms = 6.f;  // flat on the road, under every pool (the browser's render orders 5.2 to 5.6)
inline constexpr float Ghosts = 8.4f;
inline constexpr float SocketTrails = 8.74f;
}  // namespace CyberlaneFxOrder
