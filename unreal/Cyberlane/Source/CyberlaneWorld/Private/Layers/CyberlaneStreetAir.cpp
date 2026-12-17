#include "CyberlaneStreetAir.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CyberlaneWorldLog.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

ACyberlaneStreetAir::ACyberlaneStreetAir() {
  PrimaryActorTick.bCanEverTick = true;
  PrimaryActorTick.bStartWithTickEnabled = false;
  Quads = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Quads"));
  SetRootComponent(Quads);
  Quads->SetCastShadow(false);
  Quads->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

bool ACyberlaneStreetAir::Setup(const TCHAR* Name, int32 Floats, bool bMoved) {
  const FString Path = FString::Printf(TEXT("/Game/StreetLife/%s.%s"), Name, Name);
  UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
  UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, *Path);
  if (!Plane || !Parent) {
    UE_LOG(LogCyberlaneWorld, Warning, TEXT("CYBERLANE street life: %s missing (Build/remote.sh life builds the materials)"), *Path);
    return false;
  }
  FloatsPerInstance = Floats;
  Quads->SetStaticMesh(Plane);
  Material = UMaterialInstanceDynamic::Create(Parent, this);
  Quads->SetMaterial(0, Material);
  Quads->SetNumCustomDataFloats(Floats);
  if (bMoved) Quads->SetBoundsScale(100000.f);
  return true;
}

void ACyberlaneStreetAir::Add(const FTransform& At, TConstArrayView<float> Numbers) {
  check(Numbers.Num() == FloatsPerInstance);
  Transforms.Add(At);
  Data.Append(Numbers.GetData(), Numbers.Num());
}

int32 ACyberlaneStreetAir::Commit() {
  if (!Material || Transforms.Num() == 0) return 0;
  Quads->ClearInstances();
  Quads->AddInstances(Transforms, false, true);
  if (FloatsPerInstance > 0)
    for (int32 I = 0; I < Transforms.Num(); ++I)
      Quads->SetCustomData(I, MakeArrayView(&Data[I * FloatsPerInstance], FloatsPerInstance), I == Transforms.Num() - 1);
  const int32 Count = Transforms.Num();
  Transforms.Empty();
  Data.Empty();
  return Count;
}

void ACyberlaneStreetAir::FollowFocus(FName Parameter) {
  FocusParameter = Parameter;
  SetActorTickEnabled(true);
}

void ACyberlaneStreetAir::Tick(float DeltaSeconds) {
  Super::Tick(DeltaSeconds);
  const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
  if (!Camera || !Material) return;
  // The point on the road the camera looks at.
  const FVector From = Camera->GetCameraLocation();
  const FVector Dir = Camera->GetCameraRotation().Vector();
  const FVector Focus = Dir.Z < -1e-3 ? From + Dir * (-From.Z / Dir.Z) : From;
  Material->SetVectorParameterValue(FocusParameter, FLinearColor(Focus.X, Focus.Y, 0.f, 0.f));
}
