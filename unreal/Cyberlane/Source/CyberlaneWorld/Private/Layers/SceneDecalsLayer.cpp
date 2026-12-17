// The scene description's decals: leaks, grime, stains, cracks, graffiti, posters, stickers, litter, floor inlays.
// Each is one cell of a delivered atlas (Build/make_decals.py builds a material instance per cell), projected onto
// whatever stands there. Entry: { "m": instance name, "p": position, "d": direction of projection, "u": the
// picture's up (all three.js axes, metres), "s": [width, height, depth] in metres, "o": opacity (optional),
// "order": sort order (optional) }.
#include "CyberlaneCoords.h"
#include "CyberlaneJson.h"
#include "CyberlaneWorldLayerRegistry.h"
#include "CyberlaneWorldLog.h"
#include "Components/DecalComponent.h"
#include "Engine/DecalActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"


using namespace CyberlaneJson;

static void BuildSceneDecals(UWorld* W, const FJsonObject& Root) {
  const TArray<TSharedPtr<FJsonValue>>* Decals;
  if (!Root.TryGetArrayField(TEXT("decals"), Decals)) return;
  TMap<FString, UMaterialInterface*> Looks;
  int32 Count = 0, Missing = 0;
  for (const TSharedPtr<FJsonValue>& V : *Decals) {
    const FJsonObject& O = *V->AsObject();
    TArray<double> P, D, U, S;
    if (!Arr(O, TEXT("p"), P) || !Arr(O, TEXT("d"), D) || !Arr(O, TEXT("u"), U) || !Arr(O, TEXT("s"), S)) continue;
    if (P.Num() < 3 || D.Num() < 3 || U.Num() < 3 || S.Num() < 3) continue;
    const FString Name = O.GetStringField(TEXT("m"));
    UMaterialInterface** Known = Looks.Find(Name);
    UMaterialInterface* Look = Known ? *Known : Looks.Add(Name, LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Decals/%s.%s"), *Name, *Name)));
    if (!Look) {
      ++Missing;
      continue;
    }
    // The decal projects along its X axis; its Z axis is the picture's up.
    const FVector Forward = CyberlaneCoords::ThreeDir(D[0], D[1], D[2]).GetSafeNormal();
    FVector Up = CyberlaneCoords::ThreeDir(U[0], U[1], U[2]);
    Up = (Up - Forward * FVector::DotProduct(Up, Forward)).GetSafeNormal();
    if (Up.IsNearlyZero()) continue;
    const FRotator Rotation = FRotationMatrix::MakeFromXZ(Forward, Up).Rotator();
    ADecalActor* Actor = W->SpawnActor<ADecalActor>(CyberlaneCoords::ThreeToWorld(P[0], P[1], P[2]), Rotation);
    if (!Actor) continue;
    UDecalComponent* C = Actor->GetDecal();
    C->SetWorldRotation(Rotation);   // the actor's decal is turned against the actor itself
    C->DecalSize = FVector(S[2] * 50.0, S[0] * 50.0, S[1] * 50.0);
    C->FadeScreenSize = 0.0;   // a cigarette end is still there at the match camera
    C->SortOrder = static_cast<int32>(Num(O, TEXT("order"), 0));
    const double Opacity = Num(O, TEXT("o"), 1.0);
    if (Opacity < 0.999) {
      UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Look, C);
      Mid->SetScalarParameterValue(TEXT("Opacity"), Opacity);
      C->SetDecalMaterial(Mid);
    } else {
      C->SetDecalMaterial(Look);
    }
    C->MarkRenderStateDirty();
    ++Count;
  }
  UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE decals: %d of %d looks, %d without a look"), Count, Looks.Num(), Missing);
}

CYBERLANE_REGISTER(WorldLayer, SceneDecals) {
  Registry.Add(TEXT("SceneDecals"), FCyberlaneWorldLayerEntry{30, [](const FCyberlaneWorldBuild& B) { BuildSceneDecals(B.World, *B.Scene); }});
}
