// The storm grates' covers on the road, where the browser client laid them (reference: world/accessPlan.ts,
// world/accessCovers.ts): the drain the steam rises from. Projected flush onto the road as deferred decals with
// M_Grate (Build/make_street_life.py), so they share the wet road's surface and sit embedded in the asphalt. When
// Layers/MarkingsLayer.cpp draws view::Mark (World.md 5.4), the grates are its `MarkKind::Grate` and this file goes.
#include "Components/DecalComponent.h"
#include "CyberlaneCoords.h"
#include "CyberlaneJson.h"
#include "CyberlaneWorldLayerRegistry.h"
#include "CyberlaneWorldLog.h"
#include "Engine/DecalActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

using namespace CyberlaneJson;

CYBERLANE_REGISTER(WorldLayer, Grates) {
  Registry.Add(TEXT("Grates"), FCyberlaneWorldLayerEntry{31, [](const FCyberlaneWorldBuild& B) {
    if (!B.Scene) return;
    const TArray<TSharedPtr<FJsonValue>>* Grates;
    if (!Sub(*B.Scene, TEXT("streetLife")).TryGetArrayField(TEXT("grates"), Grates)) return;
    UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/StreetLife/M_Grate.M_Grate"));
    if (!Look) {
      UE_LOG(LogCyberlaneWorld, Warning, TEXT("CYBERLANE street life: /Game/StreetLife/M_Grate.M_Grate missing (Build/remote.sh life builds the materials)"));
      return;
    }
    int32 Count = 0;
    for (const TSharedPtr<FJsonValue>& V : *Grates) {
      const FJsonObject& O = *V->AsObject();
      const double Angle = Num(O, TEXT("angle"), 0.0);
      const double Width = Num(O, TEXT("width"), 2.1);
      const double Depth = Num(O, TEXT("depth"), 0.82);
      // Project straight down (+X = world -Z); local +Z (picture up) runs across the grate's depth and local +Y
      // runs along its width (map (cos angle, sin angle)), matching SceneDecalsLayer.cpp and M_Grate's UV remap.
      const FVector Forward(0.0, 0.0, -1.0);
      const FVector Up(FMath::Sin(Angle), -FMath::Cos(Angle), 0.0);
      const FRotator Rotation = FRotationMatrix::MakeFromXZ(Forward, Up).Rotator();
      ADecalActor* Actor = B.World->SpawnActor<ADecalActor>(
        CyberlaneCoords::MapToWorld(Num(O, TEXT("x"), 0.0), Num(O, TEXT("y"), 0.0), 0.0), Rotation);
      if (!Actor) continue;
      UDecalComponent* C = Actor->GetDecal();
      C->SetWorldRotation(Rotation);   // the actor's decal is turned against the actor itself
      C->DecalSize = FVector(12.0, Width * 50.0, Depth * 50.0);
      C->FadeScreenSize = 0.0;
      C->SortOrder = -1;               // road grime and litter decals lay over the embedded cover
      C->SetDecalMaterial(Look);
      C->MarkRenderStateDirty();
      ++Count;
    }
    UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE grates: %d covers"), Count);
  }});
}
