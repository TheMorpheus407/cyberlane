#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CyberlaneStreetAir.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

/**
 * A field of instanced unit quads whose whole motion and look is material code (Fx.md 1): steam wisps, rain
 * splashes, the traffic below, sign auras, grate covers. A layer spawns one per material, adds its instances with
 * their per-instance numbers and commits; nothing runs on the CPU afterwards, except for a field that follows the
 * camera's focus (FollowFocus), which tells its material where that is each frame.
 * Materials: Build/make_street_life.py, below /Game/StreetLife.
 */
UCLASS()
class ACyberlaneStreetAir : public AActor {
  GENERATED_BODY()
public:
  ACyberlaneStreetAir();
  /** The material /Game/StreetLife/<Name> and the count of numbers per instance. `bMoved`: the material moves the
   *  quads away from where their instances stand, so they are never culled by the instances' own bounds. False when
   *  the material is missing (logged; the field then draws nothing). */
  bool Setup(const TCHAR* Name, int32 Floats, bool bMoved);
  void Add(const FTransform& At, TConstArrayView<float> Numbers = {});
  /** Hands the added instances to the renderer; returns their count. */
  int32 Commit();
  UMaterialInstanceDynamic* Look() const { return Material; }
  /** Each frame the vector parameter gets the point on the road the camera looks at (cm). */
  void FollowFocus(FName Parameter);
  virtual void Tick(float DeltaSeconds) override;

private:
  UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Quads;
  UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
  FName FocusParameter;
  int32 FloatsPerInstance = 0;
  TArray<FTransform> Transforms;
  TArray<float> Data;
};
