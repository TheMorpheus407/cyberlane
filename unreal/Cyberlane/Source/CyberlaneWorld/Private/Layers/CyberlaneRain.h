#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CyberlaneRain.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

/**
 * The rain around the camera's focus: instanced quads whose whole motion is material code (M_Rain), so that a drop
 * costs nothing on the CPU. The actor only tells the material where the focus is. Numbers: docs/unreal/modules/World.md 5.6.
 */
UCLASS()
class ACyberlaneRain : public AActor {
  GENERATED_BODY()
public:
  ACyberlaneRain();
  /** Drops alive at once (1,100 at high, 480 at medium). */
  void SetDrops(int32 Count);
  /** Brightness of the streaks relative to the browser's (scene key "rainStrength"; a darker street needs less). */
  void SetStrength(float Strength);
  virtual void Tick(float DeltaSeconds) override;

private:
  UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Streaks;
  UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
};
