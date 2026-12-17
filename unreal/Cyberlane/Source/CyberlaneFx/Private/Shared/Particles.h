// A piece of the shared particles (docs/unreal/modules/fx/shared.md, "The shared particles"): what the recipes of
// Contact, Muzzle, ChargePulse, Deaths, RespawnColumn, StructureFx and Pickups name as "shape, orientation, size,
// colour, alpha, life", turned into one instance of the shape's pool (Runtime/SharedPools.cpp). Written once here so
// that the seven files state their recipes and nothing else.
// Browser reference: vfx.ts:12-79, 261-326 (emit), vfxParticle.ts:1-52.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/FrameRead.h"

namespace CyberlaneFxParticles {

/** One piece, in the sheet's units (metres, seconds). */
struct FPiece {
  /** The shape's pool: "shared:particleGlow", "shared:particleRing", ... */
  FName Pool;
  /** Where its centre is, Unreal centimetres. */
  FVector At = FVector::ZeroVector;
  /** Half-extent in metres; `Tall` is the other half-extent (0: the orientation's default). */
  double Size = 1.0;
  double Tall = 0.0;
  FLinearColor Colour = FLinearColor::White;
  float Alpha = 1.f;
  float Life = 0.3f;
  double Delay = 0.0;
  /** Size at the end of its life over its size at the start (linear in t). */
  float Grow = 1.f;
  /** Metres per second upwards. */
  double Rise = 0.0;
  /** The shape's own number (a ring's start radius, the shards' count, a diamond's fill, the charge level ...). */
  float Extra = 0.f;
  /** Non-zero: the piece is held, redrawn every frame under this tag instead of starting anew. */
  int32 Tag = 0;
};

inline FCyberlaneFxMesh Mesh(FCyberlaneFxRuntime& Fx, const FPiece& Piece, double Across) {
  FCyberlaneFxMesh M;
  M.Pool = Piece.Pool;
  M.At = Piece.At;
  M.Life = Piece.Life;
  M.Delay = Piece.Delay;
  M.Velocity = FVector(0.0, 0.0, CyberlaneFxRead::Metres(Piece.Rise));
  // The quad reaches from -1 to 1 on its side and its up: a half-extent is a scale.
  M.Scale0 = FVector(CyberlaneFxRead::Metres(Piece.Size), 100.0, CyberlaneFxRead::Metres(Across));
  if (Piece.Grow != 1.f) M.Scale1 = FVector(M.Scale0.X * Piece.Grow, M.Scale0.Y, M.Scale0.Z * Piece.Grow);
  M.Ease = 1.f;  // the size runs linearly in t, as the browser's did
  M.Team = Piece.Colour;
  M.Extra = FVector4f(Piece.Extra, Fx.Random().FRand(), Piece.Alpha, 0.f);
  M.Tag = Piece.Tag;
  return M;
}

/** Faces the camera: half-width `Size`, half-height `Tall` (0: `Size`). */
inline void Billboard(FCyberlaneFxRuntime& Fx, const FPiece& Piece) {
  FCyberlaneFxMesh M = Mesh(Fx, Piece, Piece.Tall > 0.0 ? Piece.Tall : Piece.Size);
  M.bBillboard = true;
  Fx.Emit(M);
}

/** Flat on the road at the height of `At` (the recipes' default is 0.07 m), not turned: its upper edge to the north. */
inline void Ground(FCyberlaneFxRuntime& Fx, const FPiece& Piece) {
  FCyberlaneFxMesh M = Mesh(Fx, Piece, Piece.Tall > 0.0 ? Piece.Tall : Piece.Size);
  M.Rot = CyberlaneFxRot(0.0, -UE_DOUBLE_HALF_PI);
  Fx.Emit(M);
}

/** A ribbon along a direction: half-length `Size`, half-width `Tall` (0: 0.4 x `Size`), its width turned to the camera. */
inline void Along(FCyberlaneFxRuntime& Fx, const FPiece& Piece, const FVector& Direction) {
  FCyberlaneFxMesh M = Mesh(Fx, Piece, Piece.Tall > 0.0 ? Piece.Tall : 0.4 * Piece.Size);
  M.bBillboard = true;
  M.Axis = Direction;
  Fx.Emit(M);
}

/** The height the recipes give a ground piece that names none. */
inline constexpr double GroundHeightMetres = 0.07;

}  // namespace CyberlaneFxParticles
