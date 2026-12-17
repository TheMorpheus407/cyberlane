#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Subsystems/WorldSubsystem.h"
#include "client/view/frame.h"
#include "CyberlaneWorldSubsystem.generated.h"

/**
 * What the world offers the other pieces: the built scene and the ground. Get it with
 * GetWorld()->GetSubsystem<UCyberlaneWorldSubsystem>(). Positions are map metres (CyberlaneCoords.h).
 */
UCLASS()
class CYBERLANEWORLD_API UCyberlaneWorldSubsystem : public UWorldSubsystem {
  GENERATED_BODY()
public:
  /** Builds the world of a scene file, layer by layer (CyberlaneWorldLayerRegistry.h). False when the file cannot be read. */
  bool LoadScene(const FString& File);
  bool IsLoaded() const { return Scene.IsValid(); }
  /** Takes down everything LoadScene built (every actor its layers spawned), so that another scene can be built. */
  void Unload();
  const FJsonObject* GetScene() const { return Scene.Get(); }

  FString MapId;
  double MapWidth = 240.0, MapHeight = 150.0;
  /** Height of the block tops between the walkable areas (world/fields.ts, ROOF_Y). */
  static constexpr double DeckHeight = 0.895;

  /**
   * Builds the world when Frame.world carries another revision than the built one (every actor the module spawned
   * goes, the layers build again in ascending order), then runs the layers' frame hooks (World.md, section 4).
   */
  void ApplyFrame(const cl::view::Frame& Frame);

  /** The rules core's walkable grid (0.5 m cells), as the scene file carries it. */
  bool IsWalkable(double X, double Y) const;
  /** Height of the ground a thing stands on at a map position: 0 where units walk, the deck elsewhere on the map. */
  double GroundHeight(double X, double Y) const { return IsWalkable(X, Y) ? 0.0 : DeckHeight; }
  /** The fog value at a map point, 0 unseen to 1 seen: Figures and Fx dim what stands in unseen ground. */
  float Seen(double X, double Y) const;

private:
  /** The revision of the layout the layers were built from; unset until a frame brought one. */
  TOptional<uint32> BuiltRevision;
  TSharedPtr<FJsonObject> Scene;
  /** What the layers spawned while the scene was built. */
  TArray<TWeakObjectPtr<AActor>> Built;
  double WalkCell = 0.5;
  int32 WalkCols = 0, WalkRows = 0;
  TBitArray<> Walk;
};
