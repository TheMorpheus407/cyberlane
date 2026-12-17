/**
 * AFK effect palette and helpers from docs/unreal/modules/fx/afk.md, "AfkPalette.cpp"
 * (143–160), and docs/unreal/modules/Fx.md (354). Browser references:
 * packages/client/src/game/afkFx/palette.ts (1–50) and
 * packages/client/src/game/afkFx/basicAttack.ts (15–36).
 */
#pragma once

#include "CoreMinimal.h"

/** Supplies the spark pool and scales the chip count. */
class FCyberlaneFxRuntime;

/** Colours, modes and helpers shared by AFK's effects. */
namespace CyberlaneAfk {
/** Brick red, the kit accent, from sRGB #ff5a3c. */
extern const FLinearColor Brick;
/** Key white, the accent of keycaps and emotes, from sRGB #f2ece4. */
extern const FLinearColor KeyWhite;
/** Pitch in radians that faces a plate toward the match camera at yaw zero. */
inline constexpr float CameraTilt = 0.66f;

/** Four corner brackets closing on a target. */
inline constexpr float PlateBrackets = 0.f;
/** Square ring on the road. */
inline constexpr float PlateSquareRing = 1.f;
/** Uplink frame with clockwise progress. */
inline constexpr float PlateProgress = 2.f;
/** Pixel floor grid. */
inline constexpr float PixelGrid = 0.f;
/** Upright chest-display emote. */
inline constexpr float PixelEmote = 1.f;
/** Smiling chest-display glyph. */
inline constexpr float GlyphSmile = 0.f;
/** Crossed-out eyes. */
inline constexpr float GlyphDead = 1.f;
/** Alert glyph. */
inline constexpr float GlyphAlert = 2.f;
/** Play triangle glyph. */
inline constexpr float GlyphPlay = 3.f;
/** Dotted rail. */
inline constexpr float RailDotted = 0.f;
/** Solid rail with running pulses. */
inline constexpr float RailSolid = 1.f;

/** Prep plate and light, 1000 + unit. */
inline constexpr int32 PrepTagBase = 1000;
/** Uplink frame and light, 2000 + unit. */
inline constexpr int32 UplinkTagBase = 2000;
/** Uplink antenna rail, 2100 + 2 × unit + k, where k is the antenna index (0 or 1). */
inline constexpr int32 UplinkAntennaTagBase = 2100;
/** Cast hold light, 3000 + unit. */
inline constexpr int32 CastHoldTagBase = 3000;
/** Dash light, 5000 + unit. */
inline constexpr int32 DashTagBase = 5000;
/** Shot keycap and light, 40000 + projectile id. */
inline constexpr int32 ShotKeycapTagBase = 40000;
/** Shot rail, 50000 + projectile id. */
inline constexpr int32 ShotRailTagBase = 50000;

/** Orientation and length of a rail emitted at its first point. */
struct FCyberlaneAfkLine {
  /** Ground yaw in radians, measured from map south toward east. */
  double Yaw;
  /** Pitch in radians, negative for a rising rail. */
  double Pitch;
  /** Three-dimensional distance between the endpoints in centimetres. */
  double Length;
};

/** Yaw, pitch and length from A to B, both world points in centimetres including height. */
FCyberlaneAfkLine LineBetween(const FVector& A, const FVector& B);

/** ScaledCount(Count) diamond sparks at ground point At and Height (cm), scattered about unit
 *  ground direction Dir at base Speed (cm/s). Chips cycle through key white, brick and Colour. */
void KeyChips(FCyberlaneFxRuntime& Runtime, const FVector2D& At, float Height, const FVector2D& Dir, int32 Count, float Speed,
              const FLinearColor& Colour);
}  // namespace CyberlaneAfk
