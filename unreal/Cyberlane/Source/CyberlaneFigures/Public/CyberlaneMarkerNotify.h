#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "CyberlaneMarkerNotify.generated.h"

/**
 * A marker of the model tables (fire, hit, cast, go, land, peak, down, snap) on an animation sequence.
 * Build/import_figures.py writes one per marker and clip, so that the tables stay the one source of the times;
 * the attack and cast timing of this module reads them from the sequence.
 */
UCLASS()
class CYBERLANEFIGURES_API UCyberlaneMarkerNotify : public UAnimNotify {
  GENERATED_BODY()
public:
  UPROPERTY(EditAnywhere, Category = "Cyberlane")
  FName Marker;

  virtual FString GetNotifyName_Implementation() const override { return Marker.ToString(); }
};
