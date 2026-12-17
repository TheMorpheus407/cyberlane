#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CyberlaneFxSparks.generated.h"

class UInstancedStaticMeshComponent;

/** What a spark is drawn as (reference: packages/client/src/game/sudoFx/sparks.ts). */
enum class ECyberlaneSpark : uint8 { Streak, Diamond, StarFlare, Ember };

/** One spark to start. Positions and velocities are Unreal world space (cm, cm/s); times are seconds. */
struct FCyberlaneSparkSpec {
  ECyberlaneSpark Kind = ECyberlaneSpark::Streak;
  FVector Origin = FVector::ZeroVector;
  FVector Velocity = FVector::ZeroVector;
  FLinearColor Colour = FLinearColor::White;
  float Size = 10.f;      // half-extent in cm
  float Life = 0.3f;
  float Gravity = 750.f;  // cm/s^2 downwards (negative rises)
  float Drag = 2.6f;      // per second
  float Stretch = 1.f;    // length over width for streaks
  float Hdr = 2.1f;       // brightness above white
  float Spin = 0.f;       // rad/s about the view axis; 0 = the kind's own (Diamonds: +- 4.5 by the instance's random)
};

/**
 * The spark pool of the effect runtime: a fixed number of instanced quads whose whole motion (ballistic flight
 * with drag, stretch along the velocity, fade, facing the camera) is material code (M_FxSpark), so that a live
 * spark costs nothing on the CPU. Starting one writes one instance's data; the oldest is taken when all are in use.
 */
UCLASS()
class CYBERLANEFX_API ACyberlaneFxSparks : public AActor {
  GENERATED_BODY()
public:
  ACyberlaneFxSparks();
  static constexpr int32 Capacity = 2048;
  void Emit(const FCyberlaneSparkSpec& Spec);
  /** Several at once. */
  void Emit(TConstArrayView<FCyberlaneSparkSpec> Specs);
  virtual void BeginPlay() override;

private:
  void Write(int32 Slot, const FCyberlaneSparkSpec& Spec);
  UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Quads;
  int32 Next = 0;
};
