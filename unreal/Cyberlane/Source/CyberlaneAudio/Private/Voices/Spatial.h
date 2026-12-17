/**
 * Positional sound gain and pan, from Audio.md section 3.1 and audio/sheet.md
 * section 4 (packages/client/src/audio/mixModel.ts lines 209-240).
 */
#pragma once

#include "CoreMinimal.h"

/** Constants for positional gain and stereo pan. */
namespace CyberlaneSpatialNumbers {
/** Distance in zoom-adjusted metres through which gain stays at one. */
inline constexpr float NearMetres = 11.f;
/** Distance in zoom-adjusted metres at which gain reaches zero. */
inline constexpr float FarMetres = 32.f;
/** Exponent of the gain falloff between the near and far distances. */
inline constexpr float FallPower = 1.6f;
/** Maximum absolute pan on the stereo scale from -1 to 1. */
inline constexpr float MaxPan = 0.85f;
/** Lateral distance in metres that reaches maximum pan at default zoom. */
inline constexpr float PanMetres = 13.5f;
/** Multiplier on north-south displacement for the distance calculation. */
inline constexpr float DepthScale = 1.2f;
/** Lower limit of the camera distance ratio. */
inline constexpr float ZoomMin = 0.65f;
/** Upper limit of the camera distance ratio. */
inline constexpr float ZoomMax = 1.65f;
/** Lower and upper limit of the view's width ratio (aspect / (16/9)). */
inline constexpr float WidthMin = 1.f;
inline constexpr float WidthMax = 3.f;
}  // namespace CyberlaneSpatialNumbers

/** Camera focus and zoom at which the viewer listens. */
struct FCyberlaneListener {
  /** Camera focus on the ground in map metres, with X east and Y south. */
  FVector2D Focus = FVector2D::ZeroVector;
  /** Camera distance divided by the default distance of 24 metres. */
  float Zoom = 1.f;
  /** How much wider than 16:9 the view is (aspect / (16/9)); 1 for 16:9 and narrower views. */
  float Width = 1.f;
};

/** Linear gain and stereo pan of a sound at the listener. */
struct FCyberlaneSpatial {
  /** Linear amplitude multiplier from zero (silent) to one (full gain). */
  float Gain = 1.f;
  /** Stereo pan from -1 (left) through zero (centre) to 1 (right). */
  float Pan = 0.f;
};

/**
 * Returns gain and pan for Position in map metres relative to Listener.Focus.
 * Both offsets are divided by the clamped zoom, the X offset also by the clamped width (a view wider than 16:9 hears
 * its edge as a 16:9 view does), and the Y offset is scaled by DepthScale.
 * For the resulting distance d in metres, gain is one through 11, zero from 32,
 * and (1 - (d - 11) / 21)^1.6 in between. Pan is the adjusted X offset divided by
 * PanMetres and scaled by MaxPan, clamped to ±MaxPan, or zero when bMono is set.
 */
FCyberlaneSpatial CyberlaneSpatialize(const FCyberlaneListener& Listener, const FVector2D& Position, bool bMono);
