/** HALO drawing helpers from docs/unreal/modules/fx/halo.md, "HaloDraw.cpp", and docs/unreal/modules/Fx.md,
 * "Files of the kits". Browser reference: packages/client/src/game/haloFx/draw.ts:9-27,41-299.
 * Meshes carry the given team colour and cobalt accent. Ground points are map metres (X east, Y south).
 * Three-dimensional points use the same axes with Z up. Dimensions are metres, lifetimes seconds, angles radians.
 */
#pragma once

#include "CoreMinimal.h"
#include "Misc/Optional.h"

class FCyberlaneFxRuntime;

namespace HaloDraw {
/** Equaliser bars around a ring. */
inline constexpr int32 RING_BARS = 28;
/** Equaliser bars across a row. */
inline constexpr int32 ROW_BARS = 17;
/** Standing ring tilt in radians, 38 degrees for a camera pitch of 52 degrees. */
inline constexpr float RING_FACE_CAMERA = 0.6632f;
static_assert(RING_FACE_CAMERA >= (90 - 52) * UE_PI / 180 - 0.00005f && RING_FACE_CAMERA <= 38 * UE_PI / 180 + 0.00005f);
/** Maximum turn of standing rings toward a shot, in radians. */
inline constexpr float RING_TURN = 0.5f;
/** Glint size as a share of spark size. */
inline constexpr float GLINT_SIZE = 0.6f;
/** Cable strip width in metres. */
inline constexpr float CABLE_WIDTH = 0.15f;
/** Seconds a cable piece outlives its last refresh. */
inline constexpr float CABLE_HOLD = 0.08f;

/** Ground axes and heading of the aim. */
struct FAim {
  /** Direction along the aim, normalised for nonzero displacement. */
  FVector2D U;
  /** Right of the aim, (U.Y, -U.X). */
  FVector2D N;
  /** Heading from map +Y toward +X in radians. */
  float Yaw;
};

/** Orientation and length of a strip joining two points. */
struct FSpan {
  /** Ground heading in radians. */
  float Yaw;
  /** Elevation above the ground plane in radians. */
  float Pitch;
  /** Three-dimensional distance in metres. */
  float Length;
};

/** Shape and brightness of a sound-wave strip. */
struct FWaveOpts {
  /** Wave mode (0 pulse, 1 pluck, 2 held, 3 flatline). */
  int32 Mode = 1;
  /** Wave cycles per metre. */
  float PerMetre = 0.75f;
  /** Amplitude as a share of half the strip width. */
  float Amp = 0.8f;
  /** Relative overtone strength. */
  float Overtone = 1;
  /** Pulse packet length as a share of the strip. */
  float Packet = 0.45f;
  /** HDR intensity. */
  float Hdr = 1.15f;
  /** Pitch in radians, positive lifts the far end. */
  float Pitch = 0;
  /** Roll about the strip in radians. */
  float Roll = 0;
  /** Held instance tag, zero for a new wave. */
  int32 Tag = 0;
};

/** Shape and brightness of concentric rings. */
struct FRingOpts {
  /** Ring mode (0 burst, 1 held, 2 fronts, 3 progress, 4 closing). */
  int32 Mode = 0;
  /** Number of rings, from one to six. */
  int32 Count = 3;
  /** Initial radius as a share of Radius. */
  float From = 1;
  /** Wave-front span in radians, or progress from zero to one. */
  float Span = 0;
  /** Angle of the gap in the second ring in radians. */
  float GapAt = 0.9f;
  /** Relative line weight. */
  float Weight = 1;
  /** Strength of the inner light pool. */
  float Pool = 0;
  /** HDR intensity. */
  float Hdr = 1.1f;
  /** Forward heading of ground rings in radians. */
  float Yaw = 0;
  /** Ground ring height above the road in metres. */
  float H = 0.09f;
  /** Held instance tag, zero for new rings. */
  int32 Tag = 0;
  /** Exponent easing the radius to its final value. */
  float EasePower = 2.2f;
};

/** Follow-spot shape and brightness. */
struct FSpotOpts {
  /** A held lamp keeps its brightness throughout its life. */
  bool bHeld = false;
  /** HDR intensity. */
  float Hdr = 1.0f;
  /** Final radius in metres, defaulting to the starting radius. */
  TOptional<float> RadiusEnd;
  /** Lamp lean about the mesh X axis in radians. */
  float LeanX = 0;
  /** Lamp lean about the mesh Z axis in radians. */
  float LeanZ = 0;
  /** Amount the lamp dims, from zero to one. */
  float Dim = 0;
  /** Strength of the light shafts. */
  float Shafts = 1;
  /** Held instance tag, zero for a new spot. */
  int32 Tag = 0;
};

/** Level, heading and brightness of equaliser bars. */
struct FBarOpts {
  /** Bar mode, defaulting to beat (0) around a ring or flatline (2) across a row. */
  TOptional<int32> Mode;
  /** Live share of the bars. */
  float Level = 1;
  /** HDR intensity. */
  float Hdr = 1.1f;
  /** Held instance tag, zero for new bars. */
  int32 Tag = 0;
  /** Ground heading in radians. */
  float Yaw = 0;
};

/** Sweep, tilt and brightness of an arc band. */
struct FArcOpts {
  /** Sweep direction, +1 from his left to his right or -1 the other way. */
  int32 Side = 1;
  /** Arc mode (0 cable, 1 ribbon). */
  int32 Mode = 0;
  /** Coils or wave cycles along the band. */
  float Turns = 18;
  /** HDR intensity. */
  float Hdr = 1.15f;
  /** Tilt of the arc plane in radians. */
  float Bank = 0;
  /** Angle swept during the arc's life in radians. */
  float Swing = 0;
};

/** Ground aim for a displacement (Dx, Dy) in metres. */
FAim AimOf(float Dx, float Dy);

/** Directed span between two points in map metres. */
FSpan SpanOf(const FVector& A, const FVector& B);

/** Sound-wave strip from At at height H running Length along Yaw. */
void Wave(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float H, float Yaw, float Length, float Width, const FLinearColor& Team,
          const FWaveOpts& Opts = {});

/** Concentric rings lying on the ground at At. */
void GroundRings(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float Radius, const FLinearColor& Team, const FRingOpts& Opts = {});

/** Camera-facing rings at height H, turning toward the shot along Yaw. */
void StandingRings(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float H, float Yaw, float Radius, const FLinearColor& Team,
                   const FRingOpts& Opts = {});

/** Follow-spot standing 0.02 m above the road. */
void Spot(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float Radius, float Height, const FLinearColor& Team,
          const FSpotOpts& Opts = {});

/** Ring of 28 equaliser bars standing 0.03 m above the road. */
void BarRing(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float Radius, float Height, const FLinearColor& Team,
             const FBarOpts& Opts = {});

/** Row of 17 equaliser bars extending HalfWidth to either side of At. */
void BarRow(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float HalfWidth, float Height, const FLinearColor& Team,
            const FBarOpts& Opts = {});

/** Arc band around At at height H, centred on Yaw. */
void Arc(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float H, float Yaw, float Radius, const FLinearColor& Team,
         const FArcOpts& Opts = {});

/** Sound-wave strip pitched and stretched from A to B. */
void WaveBetween(FCyberlaneFxRuntime& Runtime, float Life, const FVector& A, const FVector& B, float Width, const FLinearColor& Team,
                 const FWaveOpts& Opts = {});

/** Silver streaks and team diamonds at height H, with budget-scaled Count, Speed in m/s, directional scatter ConeSpread and size multiplier Size. */
void Glints(FCyberlaneFxRuntime& Runtime, const FVector2D& At, float H, const FLinearColor& Team, int32 Count, float Speed, const FVector* Dir,
            float ConeSpread, float Size = 1);

/** Straight cable from A to B for spans of at least 0.02 m, held under Tag. Thick is the width fill (0..1), Hdr the intensity. */
void CablePiece(FCyberlaneFxRuntime& Runtime, const FVector& A, const FVector& B, const FLinearColor& Team, int32 Tag, float Thick, float Hdr);
}  // namespace HaloDraw
