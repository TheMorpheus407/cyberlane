#pragma once
#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class UDecalComponent;
class UPrimitiveComponent;
class UStreamableRenderAsset;
class UWorld;
struct FStreamableHandle;

/**
 * What of the engine is still coming in for the world that stands and the view that is drawn. The loading
 * (Flow/ScreenFlow.cpp) says ready only when all of it is 0 and has stayed 0.
 */
struct FCyberlaneLoadPending {
  /**
   * Primitive components and decals whose pipeline states are still being precached, and the requests still in the
   * pipeline cache. The engine does not draw a component before its pipelines are there
   * (r.PSOPrecache.ProxyCreationStrategy 1): a decal that is still counted here is missing from the picture.
   */
  int32 Pipelines = 0;
  /** Shader jobs of the editor's game; a package brings its shaders compiled. */
  int32 Shaders = 0;
  /** Textures and meshes with a streaming request under way: more of them is coming in for the view that is drawn. */
  int32 Textures = 0;
  /** Packages still loading in the background. */
  int32 Packages = 0;
  int32 Sum() const { return Pipelines + Shaders + Textures + Packages; }
};

/** Counts FCyberlaneLoadPending for a world. The components and streamed assets it asks are listed anew twice a second. */
class FCyberlaneLoadWatch {
public:
  FCyberlaneLoadPending Measure(const UWorld& World);
  /**
   * The same without asking any component or asset: the requests in the pipeline cache, the shader jobs and the
   * packages. Costs nothing, so it may run inside a match (listing the components took 25 ms of a frame).
   */
  static FCyberlaneLoadPending MeasureQueues();
  void Reset();
  /**
   * While the loading card is up the pipeline cache compiles every request at its highest priority (the engine's
   * switch for stretches without play, PipelineStateCache::PrecachePSOsBoostToHighestPriority).
   */
  static void Hurry(bool bOn);
  /**
   * The engine's own call of a map's loading (IStreamingManager::StreamAllResources): every streaming request the
   * drawn view asks for is made at once, and the game waits up to `Seconds` for them. Returns how many are still under
   * way; 0 means every texture and mesh the view wants is in memory at the size it is drawn at. The count of
   * FCyberlaneLoadPending::Textures alone never rests: the streamer keeps a few requests moving in a standing scene.
   */
  static int32 StreamIn(float Seconds);

private:
  TArray<TWeakObjectPtr<UPrimitiveComponent>> Primitives;
  TArray<TWeakObjectPtr<UDecalComponent>> Decals;
  TArray<TWeakObjectPtr<UStreamableRenderAsset>> Streamed;
  double ListedAt = -1.0;
};

/**
 * The interface's pictures of a match (HUD, shop, icons, portraits) and every effect material, brought into memory in
 * the background behind the loading card and kept while this lives: the modules load them by path when they first
 * draw them, and find them there. The menus' own pictures (/Game/UI/Menu) are not a match's.
 */
class FCyberlaneMatchAssets {
public:
  void Request();
  void Release();
  bool IsRequested() const { return bRequested; }
  int32 NumTotal() const { return Total; }
  int32 NumDone() const;

private:
  TSharedPtr<FStreamableHandle> Handle;
  int32 Total = 0;
  bool bRequested = false;
};
