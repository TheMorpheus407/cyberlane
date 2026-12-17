// The strips of a frame (FCyberlaneFxRuntime::Strip): what the frame's step needs of them.
#pragma once

#include "CoreMinimal.h"

class FCyberlaneFxRuntime;

namespace CyberlaneFxStrips {
/** The most points a strip has; a longer path is drawn through its last points. */
inline constexpr int32 MostPoints = 40;

/**
 * Ends the frame for the strips: every strip that was not asked for since the last call is hidden.
 * UCyberlaneFxSubsystem calls it after the socket trails are stepped (they draw through Strip too).
 */
void EndFrame(FCyberlaneFxRuntime& Runtime);
}  // namespace CyberlaneFxStrips
