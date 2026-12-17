// Rain streaks around the camera's focus (reference: packages/client/src/game/world/atmosphere/rain.ts).
// Scene files switch it with "rain": "mesh" (this file's instanced quads with material code) or, for a trial
// only, "rain": "niagara" (a Niagara system that a script built; the project's content has none).
#include "CyberlaneRain.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CyberlaneWorldLayerRegistry.h"
#include "CyberlaneWorldLog.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"


ACyberlaneRain::ACyberlaneRain() {
  PrimaryActorTick.bCanEverTick = true;
  Streaks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Streaks"));
  SetRootComponent(Streaks);
  Streaks->SetCastShadow(false);
  Streaks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  // The material moves every quad far from where its instance stands: never cull by the instances' own bounds.
  Streaks->SetBoundsScale(100000.f);
}

void ACyberlaneRain::SetDrops(int32 Count) {
  UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
  UMaterialInterface* Rain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Rain.M_Rain"));
  if (!Plane || !Rain) {
    UE_LOG(LogCyberlaneWorld, Warning, TEXT("CYBERLANE rain: plane or M_Rain missing (Build/make_materials.py builds the material)"));
    return;
  }
  Streaks->SetStaticMesh(Plane);
  Material = UMaterialInstanceDynamic::Create(Rain, this);
  Streaks->SetMaterial(0, Material);
  Streaks->ClearInstances();
  TArray<FTransform> Instances;
  Instances.Init(FTransform::Identity, Count);
  Streaks->AddInstances(Instances, false, true);
  UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE rain: %d streaks as instanced quads"), Count);
}

void ACyberlaneRain::SetStrength(float Strength) {
  if (Material) Material->SetVectorParameterValue(TEXT("RainColour"), FLinearColor(0.56f, 0.78f, 1.0f) * (0.35f * Strength));
}

void ACyberlaneRain::Tick(float DeltaSeconds) {
  Super::Tick(DeltaSeconds);
  APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
  if (!Camera) return;
  // The point on the ground the camera looks at.
  const FVector From = Camera->GetCameraLocation();
  const FVector Dir = Camera->GetCameraRotation().Vector();
  const FVector Focus = Dir.Z < -1e-3 ? From + Dir * (-From.Z / Dir.Z) : From;
  if (Material) Material->SetVectorParameterValue(TEXT("RainCenter"), FLinearColor(Focus.X, Focus.Y, 900.f, 0.f));
  SetActorLocation(Focus);
}

CYBERLANE_REGISTER(WorldLayer, Rain) {
  Registry.Add(TEXT("Rain"), FCyberlaneWorldLayerEntry{60, [](const FCyberlaneWorldBuild& B) {
    FString Kind;
    if (!B.Scene || !B.Scene->TryGetStringField(TEXT("rain"), Kind)) return;
    double Drops = 1100;
    B.Scene->TryGetNumberField(TEXT("rainDrops"), Drops);
    if (Kind == TEXT("niagara")) {
      UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Fx/NS_RainTrial.NS_RainTrial"));
      ACyberlaneRain* Rain = B.World->SpawnActor<ACyberlaneRain>();
      if (System) UNiagaraFunctionLibrary::SpawnSystemAttached(System, Rain->GetRootComponent(), NAME_None, FVector(0, 0, 1800), FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, false);
      UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE rain: Niagara system %s"), System ? TEXT("spawned") : TEXT("missing"));
    } else {
      ACyberlaneRain* Rain = B.World->SpawnActor<ACyberlaneRain>();
      Rain->SetDrops(static_cast<int32>(Drops));
      double Strength = 1.0;
      if (B.Scene->TryGetNumberField(TEXT("rainStrength"), Strength)) Rain->SetStrength(Strength);
    }
  }});
}
