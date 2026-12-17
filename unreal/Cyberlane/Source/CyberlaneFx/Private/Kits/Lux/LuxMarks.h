/**
 * Shared aim, sockets and effect pieces for LUX's beats.
 * Design: docs/unreal/modules/fx/lux.md, "LuxMarks.cpp", and docs/unreal/modules/Fx.md, "Files of the kits".
 * Browser: packages/client/src/game/luxFx/marks.ts (1-110)
 * and packages/client/src/game/luxFx/draw.ts (38-64).
 * At, Ground and Offset use Unreal world centimetres. Times use seconds of the effect clock.
 */
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"

/** A direction on the ground and its orientation. */
struct FCyberlaneLuxAim {
  /** Aim's unit vector on the ground. */
  FVector2D U = FVector2D(0, 1);
  /** Caster's right on the ground, (U.Y, -U.X). */
  FVector2D N = FVector2D(1, 0);
  /** Yaw from the positive ground Y axis, atan2(U.X, U.Y) in radians. */
  float Yaw = 0.f;
};

/** Aim from the ground part of a beat's Dir. A zero ground direction gives zero U, N and Yaw. */
FCyberlaneLuxAim CyberlaneLuxAimOf(const FVector& Dir);

/**
 * Resolves applicator, pip, ponytail or headTop through Fx.Socket in bone-name order.
 * On success, returns true with the world point in Out and the answering name in Bone if supplied.
 * On failure, returns false with Out at Ground raised by 1.3, 1.55, 1.2 or 1.82 metres respectively
 * and Bone set to NAME_None if supplied.
 */
bool CyberlaneLuxSocketPoint(const FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, FName Socket, const FVector& Ground, FVector& Out,
                             FName* Bone = nullptr);

/** Anchors Mesh to Unit's answering bone (first name on fallback), with AnchorStart at the socket point and At set to Offset. */
void CyberlaneLuxOnSocket(const FCyberlaneFxRuntime& Fx, FCyberlaneFxMesh& Mesh, cl::view::EntityId Unit, FName Socket, const FVector& Ground,
                          const FVector& Offset = FVector::ZeroVector);

/** Pearl star flare of Size metres for Life seconds, with a smaller champagne star at the same point. */
void CyberlaneLuxSparkle(FCyberlaneFxRuntime& Fx, const FVector& At, float Size, float Life = 0.14f);

/** Billboard ring in Colour, growing from From to To (quad half-sizes in metres) over Life seconds. */
void CyberlaneLuxRingPop(FCyberlaneFxRuntime& Fx, const FVector& At, const FLinearColor& Colour, float From, float To, float Life);

/** Closes the iris on the PIP socket for a flash due in CloseIn seconds. */
void CyberlaneLuxPipShutter(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, const FVector& Ground, const FLinearColor& Colour, float CloseIn);

/** Schedules the iris to close min(ReleaseIn, 0.07) seconds ahead of the release at Now + ReleaseIn. */
void CyberlaneLuxPipShutterAhead(FCyberlaneFxRuntime& Fx, double Now, cl::view::EntityId Unit, const FVector& Ground, const FLinearColor& Colour,
                                 float ReleaseIn);

/** Flashes a pearl star and light at PIP and opens its iris. bStrong selects the larger flash. */
void CyberlaneLuxPipFlash(FCyberlaneFxRuntime& Fx, double Now, cl::view::EntityId Unit, const FVector& Ground, const FLinearColor& Colour,
                          bool bStrong);

/** Iris of half-size Size metres after Delay seconds, with a sparkle at Now + Delay + 0.07 seconds. */
void CyberlaneLuxShutterClick(FCyberlaneFxRuntime& Fx, double Now, float Delay, const FVector& At, const FLinearColor& Colour, float Size);

/** Glitter flakes and streaks along Dir (ground X, ground Y, up), with Count before the budget,
 * Speed in metres per second and unitless direction Spread. */
void CyberlaneLuxGlitter(FCyberlaneFxRuntime& Fx, const FVector& At, const FVector& Dir, int32 Count, float Speed, float Spread = 0.7f);

/** Starts an applicator or ponytail trail at Fx.Clock() on the answering bone (first name on fallback).
 * Trail lengths are in centimetres. An unset pool uses lux:ribbons. Returns the TrailStart handle. */
int32 CyberlaneLuxStartTrail(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, FName Socket, FCyberlaneFxTrail Trail);
