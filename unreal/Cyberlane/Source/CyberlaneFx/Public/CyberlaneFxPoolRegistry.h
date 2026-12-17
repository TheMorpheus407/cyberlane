#pragma once
#include "CoreMinimal.h"
#include "CyberlaneRegistry.h"

/** A pool's unit shape as plain arrays (Runtime/Shapes.cpp has the builders the kits share). */
struct FCyberlaneFxShape {
  TArray<FVector3f> Positions;
  TArray<FVector2f> UVs;
  TArray<int32> Triangles;
};

/**
 * A pool of the effect runtime: a fixed number of instances of one unit shape with one material
 * (Kits/<Figure>/<Figure>Pools.cpp and the files of Shared). Id is "<figure>:<pool>" or "shared:<pool>".
 */
struct FCyberlaneFxPoolEntry {
  int32 Count = 8;
  float Order = 8.f;        // draw order among effects: higher is in front
  bool bGroundFade = false; // opacity min(1, (1 - t) * 2.4) instead of the shader's own fade
  /** The shader file below Source/CyberlaneFx/Shaders, without extension ("Sudo/Slashes"); its material is /Game/Fx/M_<Kit><Pool> ("/Game/Fx/M_SudoSlashes", "/Game/Fx/M_SharedArcLines"). */
  FString Shader;
  TFunction<void(FCyberlaneFxShape&)> Shape;
};
using FCyberlaneFxPoolRegistry = TCyberlaneRegistry<FCyberlaneFxPoolEntry>;
CYBERLANE_DECLARE_REGISTRY(CYBERLANEFX_API, FxPool)
