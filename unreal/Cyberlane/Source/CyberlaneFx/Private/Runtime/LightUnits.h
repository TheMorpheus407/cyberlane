// A sheet's light in the engine's units: the two conversions every light of this module is made with (the effect
// lights of Runtime/CyberlaneFxRuntime.cpp, the combat lights of Shared/CombatLights.cpp).
#pragma once

#include "CoreMinimal.h"

namespace CyberlaneFxLight {
/**
 * One unit of the sheets' light strength in candelas (docs/unreal/modules/Fx.md 5.5: free). Set against the night
 * scene of the match: a light of strength 1 tints the road and the bodies beside it without washing them out
 * (260 cd do).
 */
inline constexpr float CandelasPerStrength = 80.f;
/**
 * A sheet's light radius is where the browser's light had lost most of its strength; its cut-off lay at
 * d^2 = 3.8 r^2 (fx/shared.md, "Lights"), which is the engine's attenuation radius: sqrt(3.8) radii.
 */
inline constexpr float AttenuationPerRadius = 1.949359f;
/** The lights' source radius, centimetres: soft highlights on the wet road instead of points. */
inline constexpr float SourceRadius = 8.f;
}  // namespace CyberlaneFxLight
