#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "client/view/frame.h"
#include "CyberlaneFigureBeats.h"
#include "CyberlaneFiguresSubsystem.generated.h"

class FCyberlaneBody;
class FCyberlaneUplinkPoses;
class UAnimSequence;
struct FCyberlaneModelInfo;

/**
 * Draws every Operative, unit and structure of the frame from the delivered models.
 * CyberlaneGame calls ApplyFrame once per drawn frame, after the client advanced, in the order
 * World, Figures, Fx, Audio, UI. The frame and the events are valid only during the call.
 */
UCLASS()
class CYBERLANEFIGURES_API UCyberlaneFiguresSubsystem : public UWorldSubsystem {
  GENERATED_BODY()
public:
  /** The live path (Private/Bodies/BodyLayers.cpp): a body per entity and structure of the frame, placed, turned and playing its clip. */
  void ApplyFrame(const cl::view::Frame& Frame);

  /** World transform of a socket or bone of a drawn body (for effects); false when the body or the name is not there. */
  bool Socket(cl::view::EntityId Entity, FName Name, FTransform& Out) const;
  /** World position of a drawn body's muzzle (where its shots and beams start); false when the body is not there. */
  bool Muzzle(cl::view::EntityId Entity, FVector& Out) const;
  /** The clip-frame beats of this frame (CyberlaneFigureBeats.h): reset in ApplyFrame, read by Fx and Audio after it. */
  FCyberlaneFigureBeats& Beats() { return FigureBeats; }
  // The leading skinned mesh of a drawn body as it is posed this frame (its pieces follow it on the same actor), or
  // nullptr when the entity has no drawn body. Fx reads it for afterimages and moves it for hit-stop and body push.
  class USkeletalMeshComponent* BodyMesh(cl::view::EntityId Entity) const;
  /**
   * What is under a map point: the body or structure whose ring or footprint holds it, the nearest first; never
   * the own Operative, never the dead. False when nothing is there.
   */
  bool Pick(const FVector2D& MapPoint, cl::view::EntityId& OutId, cl::view::Relation& OutRelation) const;
  /**
   * The same along the pointer's ray, as the browser picked (game.ts pick): the ray is sampled at five heights from
   * the ground to the body's height, a body is hit within its radius + 0.35 m (structures + 0.2 m), the nearest by
   * that share wins and an Operative is preferred by 0.15. Origin and direction in map space: (x, height, y).
   */
  bool PickRay(const FVector& Origin, const FVector& Direction, cl::view::EntityId& OutId, cl::view::Relation& OutRelation) const;
  /** The same among the bodies `Counts` takes (game.ts pick's candidates; the input decides which, Game.md 6). */
  bool PickRay(const FVector& Origin, const FVector& Direction, cl::view::EntityId& OutId, cl::view::Relation& OutRelation,
               TFunctionRef<bool(cl::view::EntityId)> Counts) const;
  /** The nearest pickable thing of a kind to a map point (0 enemy body, 1 allied body, 2 structure, 3 the own Operative). */
  bool Nearest(int32 What, const FVector2D& MapPoint, FVector2D& OutAt, int32& OutId) const;
  /** Brings a model and its clips into memory before it is seen (0 Operative by figure id, 1 unit by subtype, 2 structure by kind). */
  void Preload(int32 What, FName Name);
  /**
   * Behind the loading card (CyberlaneGame, Flow/ScreenFlow.cpp): from this call on the frame's bodies stand while the
   * screen is Loading, as they will in the match, and one more body of every listed model stands in a row at the map
   * point (0 Operative by figure id, 1 unit by subtype): the figures of seats the frame does not list yet, the Drones
   * and the neutrals. Everything a match draws has then been drawn once before the card goes, with its pipelines
   * compiled and its textures in memory (the browser's warmStand.ts). The card hides all of it.
   */
  void WarmStand(TConstArrayView<TPair<int32, FName>> Models, const FVector2D& At);
  /** Takes the row away again; the frame's bodies stay. */
  void EndWarmStand() { Stand.Reset(); }
  int32 NumWarmStand() const { return Stand.Num(); }
  /** How many bodies stand right now (entities, structures). */
  int32 NumBodies() const { return Bodies.Num(); }
  int32 NumStructures() const { return StructureBodies.Num(); }

  /** Stands the scene file's "figures" up in their clips (stills and checks; Private/Staging). Returns how many. */
  int32 Stage(const class FJsonObject& Scene);

  virtual void Deinitialize() override;

  /** An asset by object path, kept loaded for the world's life (models, sequences, the ring's material). */
  UObject* Asset(const FString& Path);
  /** The sequence of a model's clip, or nullptr. */
  UAnimSequence* Sequence(const FCyberlaneModelInfo& Model, FName Clip);

private:
  struct FStructureState {
    TSharedPtr<FCyberlaneBody> Body;
    TSharedPtr<class FCyberlaneStructureLayers> Layers;
    double DownSince = -1.0;
    float AimYaw = 0.f;
  };
  TMap<int32, TSharedPtr<FCyberlaneBody>> Bodies;
  TMap<int32, FStructureState> StructureBodies;
  /** The loading's row of bodies and its rule: bodies stand behind the card (WarmStand). */
  TArray<TSharedPtr<FCyberlaneBody>> Stand;
  bool bBehindCard = false;
  /** Departure and arrival of the Uplink on the bodies (Private/Anim/UplinkPose.h). */
  TSharedPtr<FCyberlaneUplinkPoses> Uplinks;
  UPROPERTY(Transient)
  TMap<FString, TObjectPtr<UObject>> Assets;
  struct FPickable {
    int32 Id = -1;
    FVector2D At = FVector2D::ZeroVector;
    float Radius = 0.f, Height = 1.f;
    cl::view::Relation Relation = cl::view::Relation::Neutral;
    bool bStructure = false, bOwn = false, bOperative = false;
  };
  TArray<FPickable> Pickable;
  FCyberlaneFigureBeats FigureBeats;
  float RimStrength = -1.f;
  bool bWarnedNoData = false;
};
