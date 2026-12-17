/**
 * Opal mist and oval frame helpers from docs/unreal/modules/fx/opal.md (Notation, OpalParts.cpp)
 * and docs/unreal/modules/Fx.md (sections 6 and 9).
 * Browser reference: packages/client/src/game/opalFx/pools.ts (10–34, 63–109).
 */
#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"

/** Supplies the spark pool, scaled count and mesh emission. */
class FCyberlaneFxRuntime;
/** One pooled mesh instance to start. */
struct FCyberlaneFxMesh;

/** Helpers shared by Opal's effect recipes. */
namespace CyberlaneOpal {
/** Pitch in radians that leans the top of an upright oval away from the match camera. */
inline constexpr float LEAN = -0.6f;

/** Emits ScaledCount(Count) drifting Ember dots cycling through ICE, BLUSH and PEARL.
 *  At is the ground point in world centimetres, H the height above the road in metres,
 *  Velocity the ground drift in metres per second, Spread the scatter in metres and Life the base lifetime in seconds. */
void Mist(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, const FVector2D& Velocity, int32 Count, float Spread, float Life = 0.7f);

/** Emits an upright oval with one travelling glint for Life seconds at ground point At (world centimetres).
 *  H is the centre height above the road in metres, Yaw the heading in radians, and From and To the
 *  starting and ending half-heights in metres. Team supplies the beat's team colour.
 *  Overrides can replace individual mesh values before emission. */
void OvalFrame(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, float H, float Yaw, float From, float To, const FLinearColor& Team,
               const TFunction<void(FCyberlaneFxMesh&)>& Overrides = {});
}  // namespace CyberlaneOpal
