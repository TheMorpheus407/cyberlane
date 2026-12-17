// The spark pool (docs/unreal/modules/Fx.md 5.5; fx/shared.md, "Sparks"; sudoFx/sparks.ts): 2,048 instanced quads.
// Starting a spark writes one instance; M_FxSpark (Build/make_materials.py, fx_spark) moves, turns and fades it
// from that, so a live spark costs nothing here.
#include "CyberlaneFxSparks.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

namespace CyberlaneFxSparks {
// Per instance, as M_FxSpark reads it: the instance's translation is the origin; custom data 0..2 velocity, 3 birth
// time (the world's seconds, the material's own clock), 4 life, 5 size, 6 gravity, 7 drag, 8 stretch, 9..11 colour
// times brightness, 12 kind, 13 spin.
constexpr int32 SparkFloats = 14;
constexpr int32 BirthFloat = 3;
}  // namespace CyberlaneFxSparks

ACyberlaneFxSparks::ACyberlaneFxSparks() {
  Quads = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Quads"));
  SetRootComponent(Quads);
  Quads->SetCastShadow(false);
  Quads->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Quads->SetBoundsScale(100000.f);
  Quads->NumCustomDataFloats = CyberlaneFxSparks::SparkFloats;
}

void ACyberlaneFxSparks::BeginPlay() {
  Super::BeginPlay();
  Quads->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
  if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_FxSpark.M_FxSpark")))
    Quads->SetMaterial(0, Material);
  TArray<FTransform> Instances;
  Instances.Init(FTransform::Identity, Capacity);
  Quads->AddInstances(Instances, false, true);
  // Born long ago: every slot starts dead. An instance's data reaches the renderer by itself (the component tracks
  // what changed), so nothing here or in Write marks the render state dirty: that would rebuild all 2,048.
  for (int32 I = 0; I < Capacity; ++I) Quads->SetCustomDataValue(I, CyberlaneFxSparks::BirthFloat, -1000.f, false);
}

void ACyberlaneFxSparks::Write(int32 Slot, const FCyberlaneSparkSpec& S) {
  using CyberlaneFxSparks::SparkFloats;
  Quads->UpdateInstanceTransform(Slot, FTransform(S.Origin), true, false, true);
  const float Data[SparkFloats] = {
    static_cast<float>(S.Velocity.X), static_cast<float>(S.Velocity.Y), static_cast<float>(S.Velocity.Z),
    static_cast<float>(GetWorld()->GetTimeSeconds()), S.Life, S.Size, S.Gravity, S.Drag, S.Stretch,
    S.Colour.R * S.Hdr, S.Colour.G * S.Hdr, S.Colour.B * S.Hdr, static_cast<float>(S.Kind), S.Spin};
  Quads->SetCustomData(Slot, MakeArrayView(Data, SparkFloats), false);
}

void ACyberlaneFxSparks::Emit(const FCyberlaneSparkSpec& Spec) {
  Write(Next, Spec);
  Next = (Next + 1) % Capacity;
}

void ACyberlaneFxSparks::Emit(TConstArrayView<FCyberlaneSparkSpec> Specs) {
  for (const FCyberlaneSparkSpec& Spec : Specs) Emit(Spec);
}
