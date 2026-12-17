#pragma once
#include "CoreMinimal.h"

/**
 * One place for coordinates. The rules and the map use metres with x east and y south, height up ("map space").
 * The browser client draws that as three.js (x, height, y). Unreal is centimetres, left-handed, z up:
 *   Unreal X = map x * 100, Unreal Y = map y * 100, Unreal Z = height * 100.
 * A model imported from glTF keeps its axes under the same rule (its front, glTF +Z, is Unreal +Y), so a three.js
 * world matrix converts without a correction and a browser yaw becomes the negative Unreal yaw.
 */
namespace CyberlaneCoords {
inline FVector MapToWorld(double X, double Y, double Height = 0.0) { return FVector(X * 100.0, Y * 100.0, Height * 100.0); }
inline FVector2D WorldToMap(const FVector& P) { return FVector2D(P.X / 100.0, P.Y / 100.0); }
inline FVector ThreeToWorld(double X, double Y, double Z) { return FVector(X * 100.0, Z * 100.0, Y * 100.0); }
inline FVector ThreeDir(double X, double Y, double Z) { return FVector(X, Z, Y); }

/** Browser yaw (radians about the up axis; a model's front points to map (sin yaw, cos yaw)) as an Unreal rotation. */
inline FRotator YawToRotator(double YawRadians) { return FRotator(0.0, -FMath::RadiansToDegrees(YawRadians), 0.0); }

/** Column-major three.js Matrix4 (16 numbers) as an Unreal transform. */
inline FTransform FromThreeMatrix(const TArray<double>& M) {
  const FVector X = ThreeDir(M[0], M[1], M[2]);
  const FVector Y = ThreeDir(M[8], M[9], M[10]);
  const FVector Z = ThreeDir(M[4], M[5], M[6]);
  const FVector T = ThreeToWorld(M[12], M[13], M[14]);
  return FTransform(FMatrix(FPlane(X, 0), FPlane(Y, 0), FPlane(Z, 0), FPlane(T, 1)));
}
}
