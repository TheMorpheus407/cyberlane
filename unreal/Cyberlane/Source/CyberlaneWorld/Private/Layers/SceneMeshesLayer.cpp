// Every placed model of the scene description, one instanced component per asset.
#include "CyberlaneCoords.h"
#include "CyberlaneJson.h"
#include "CyberlaneWorldLayerRegistry.h"
#include "CyberlaneWorldLog.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"


using namespace CyberlaneJson;

static void BuildSceneMeshes(UWorld* W, const FJsonObject& Root) {
  const TArray<TSharedPtr<FJsonValue>>* Meshes;
  if (!Root.TryGetArrayField(TEXT("meshes"), Meshes)) return;
  IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
  // Uncooked only: a forced rescan drops every asset the disk scan does not find, and a cooked game has no loose
  // packages, so it would empty the premade registry (found on a packaged build).
  if (!FPlatformProperties::RequiresCookedData()) Registry.ScanPathsSynchronous({TEXT("/Game/World")}, true);
  const FJsonObject& GlobalScalars = Sub(Root, TEXT("materialScalars"));
  const FJsonObject& GlobalColors = Sub(Root, TEXT("materialColors"));
  const FJsonObject& PerAsset = Sub(Root, TEXT("assetMaterials"));

  TSet<FString> NoShadow;
  const TArray<TSharedPtr<FJsonValue>>* NoShadowKeys;
  if (Root.TryGetArrayField(TEXT("noShadowAssets"), NoShadowKeys))
    for (const TSharedPtr<FJsonValue>& K : *NoShadowKeys) NoShadow.Add(K->AsString());

  TMap<FString, TArray<FTransform>> ByAsset;
  for (const TSharedPtr<FJsonValue>& V : *Meshes) {
    const FJsonObject& O = *V->AsObject();
    TArray<double> M;
    if (!Arr(O, TEXT("matrix"), M) || M.Num() != 16) continue;
    ByAsset.FindOrAdd(O.GetStringField(TEXT("asset"))).Add(CyberlaneCoords::FromThreeMatrix(M));
  }
  int32 Placed = 0, Missing = 0;
  for (const auto& KV : ByAsset) {
    TArray<FAssetData> Found;
    FARFilter Filter;
    Filter.PackagePaths.Add(FName(*(TEXT("/Game/World/") + KV.Key)));
    Filter.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
    Filter.bRecursivePaths = true;
    Registry.GetAssets(Filter, Found);
    if (Found.Num() == 0) {
      UE_LOG(LogCyberlaneWorld, Warning, TEXT("CYBERLANE asset missing: %s (%d placements)"), *KV.Key, KV.Value.Num());
      ++Missing;
      continue;
    }
    for (const FAssetData& Data : Found) {
      UStaticMesh* Mesh = Cast<UStaticMesh>(Data.GetAsset());
      if (!Mesh) continue;
      AActor* Actor = W->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity);
      UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Actor);
      C->SetStaticMesh(Mesh);
      C->SetMobility(EComponentMobility::Static);
      // A lamp's own housing must not swallow the light that sits inside it.
      C->SetCastShadow(!NoShadow.Contains(KV.Key));
      Actor->SetRootComponent(C);
      C->RegisterComponent();
      C->AddInstances(KV.Value, false, true);
      ApplyParams(C, GlobalScalars, GlobalColors);
      if (PerAsset.HasField(KV.Key)) {
        const FJsonObject& A = Sub(PerAsset, *KV.Key);
        ApplyParams(C, Sub(A, TEXT("scalars")), Sub(A, TEXT("colors")));
      }
#if WITH_EDITOR
      Actor->SetActorLabel(KV.Key);
#endif
      Placed += KV.Value.Num();
    }
  }
  UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE meshes: %d placements of %d assets, %d assets missing"), Placed, ByAsset.Num(), Missing);
}

CYBERLANE_REGISTER(WorldLayer, SceneMeshes) {
  Registry.Add(TEXT("SceneMeshes"), FCyberlaneWorldLayerEntry{10, [](const FCyberlaneWorldBuild& B) { BuildSceneMeshes(B.World, *B.Scene); }});
}
