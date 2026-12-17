#include "LoadWatch.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/DecalComponent.h"
#include "Components/PrimitiveComponent.h"
#include "ContentStreaming.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableRenderAsset.h"
#include "HAL/PlatformTime.h"
#include "UObject/UObjectHash.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "PipelineStateCache.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectIterator.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneLoad, Log, All);

namespace {
/** The lists are made from the engine's class hash (no walk over every object) and hold for this long. */
constexpr double kListSeconds = 0.5;
}  // namespace

void FCyberlaneLoadWatch::Reset() {
  Primitives.Reset();
  Decals.Reset();
  Streamed.Reset();
  ListedAt = -1.0;
}

FCyberlaneLoadPending FCyberlaneLoadWatch::Measure(const UWorld& World) {
  const double Now = FPlatformTime::Seconds();
  if (ListedAt < 0.0 || Now - ListedAt >= kListSeconds) {
    ListedAt = Now;
    Primitives.Reset();
    Decals.Reset();
    Streamed.Reset();
    ForEachObjectOfClass(UPrimitiveComponent::StaticClass(), [this, &World](UObject* Object) {
      UPrimitiveComponent* Component = static_cast<UPrimitiveComponent*>(Object);
      if (Component->IsRegistered() && Component->GetWorld() == &World) Primitives.Add(Component);
    });
    ForEachObjectOfClass(UDecalComponent::StaticClass(), [this, &World](UObject* Object) {
      UDecalComponent* Component = static_cast<UDecalComponent*>(Object);
      if (Component->IsRegistered() && Component->GetWorld() == &World) Decals.Add(Component);
    });
    ForEachObjectOfClass(UStreamableRenderAsset::StaticClass(), [this](UObject* Object) {
      UStreamableRenderAsset* Asset = static_cast<UStreamableRenderAsset*>(Object);
      if (Asset->IsStreamable()) Streamed.Add(Asset);
    });
  }
  FCyberlaneLoadPending Pending = MeasureQueues();
  for (const TWeakObjectPtr<UPrimitiveComponent>& Weak : Primitives)
    if (const UPrimitiveComponent* Component = Weak.Get(); Component && Component->IsPSOPrecaching()) ++Pending.Pipelines;
  for (const TWeakObjectPtr<UDecalComponent>& Weak : Decals)
    if (UDecalComponent* Component = Weak.Get(); Component && Component->GetPSOPrecacheComponentData().IsPSOPrecaching()) ++Pending.Pipelines;
  for (const TWeakObjectPtr<UStreamableRenderAsset>& Weak : Streamed)
    if (const UStreamableRenderAsset* Asset = Weak.Get(); Asset && Asset->HasPendingInitOrStreaming()) ++Pending.Textures;
  return Pending;
}

FCyberlaneLoadPending FCyberlaneLoadWatch::MeasureQueues() {
  FCyberlaneLoadPending Pending;
  Pending.Pipelines = static_cast<int32>(PipelineStateCache::NumActivePrecacheRequests());
#if WITH_EDITOR
  if (GShaderCompilingManager) Pending.Shaders = GShaderCompilingManager->GetNumRemainingJobs() + GShaderCompilingManager->GetNumPendingJobs();
#endif
  Pending.Packages = GetNumAsyncPackages();
  return Pending;
}

int32 FCyberlaneLoadWatch::StreamIn(float Seconds) {
  return IStreamingManager::Get().StreamAllResources(Seconds);
}

void FCyberlaneLoadWatch::Hurry(bool bOn) {
  PipelineStateCache::PrecachePSOsBoostToHighestPriority(bOn);
}

void FCyberlaneMatchAssets::Request() {
  if (bRequested) return;
  bRequested = true;
  TArray<FSoftObjectPath> Paths;
  if (const IAssetRegistry* Registry = IAssetRegistry::Get()) {
    for (const TCHAR* Root : {TEXT("/Game/UI/Art"), TEXT("/Game/UI/Gen"), TEXT("/Game/UI/Icons"), TEXT("/Game/UI/Materials"), TEXT("/Game/UI/Portraits"), TEXT("/Game/Icons"),
                              TEXT("/Game/Fx")}) {
      TArray<FAssetData> Found;
      Registry->GetAssetsByPath(FName(Root), Found, true);
      for (const FAssetData& Asset : Found) Paths.Add(Asset.GetSoftObjectPath());
    }
  }
  Total = Paths.Num();
  UE_LOG(LogCyberlaneLoad, Display, TEXT("CYBERLANE flow: %d pictures and effect materials asked for in the background"), Total);
  if (Total > 0) Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths), FStreamableDelegate(), FStreamableManager::AsyncLoadHighPriority, false, false, TEXT("CyberlaneMatch"));
}

void FCyberlaneMatchAssets::Release() {
  if (Handle.IsValid()) Handle->ReleaseHandle();
  Handle.Reset();
  Total = 0;
  bRequested = false;
}

int32 FCyberlaneMatchAssets::NumDone() const {
  if (!Handle.IsValid()) return Total;
  return Handle->HasLoadCompleted() ? Total : FMath::Min(Total - 1, FMath::FloorToInt32(Handle->GetProgress() * Total));
}
