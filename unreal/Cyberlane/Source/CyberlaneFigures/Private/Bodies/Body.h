#pragma once
#include "CoreMinimal.h"
#include "Anim/ClipDirector.h"
#include "Anim/FootPlant.h"
#include "Anim/JointTurn.h"
#include "CyberlaneFigureTable.h"
#include "client/view/types.h"

class AActor;
class UAnimSequence;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UCyberlaneFigureAnimInstance;

/** How a body is told apart on the street: its team's colour on the rim and on the ring under it. */
struct FCyberlaneBodyLook {
  FLinearColor Team = FLinearColor::White;
  float RimStrength = 0.f;
  /** 0: no ring (structures). */
  float RingRadius = 0.f;
};

/**
 * One drawn body: an Operative, a unit or a structure. The delivered model as it was imported (the leading mesh
 * and its pieces on one skeleton), the anim instance that blends its clips, the ring. It knows nothing of the
 * frame: the layers (BodyLayers.cpp) create it, place it, tell it what to play and drop it.
 * A figure with spring chains (SUDO, Anim/SudoSprings.h) runs them after its clips; a body shown again or placed
 * more than 2 m from where it stood starts them afresh.
 * What the per-kind files of Figures.md add (OperativeBody: sockets, LED pulse, concealment; UnitBody;
 * StructureBody: aim bones, lights) builds on this class.
 */
class FCyberlaneBody {
public:
  using FLoad = TFunctionRef<UObject*(const FString&)>;

  FCyberlaneBody(UWorld& World, const FCyberlaneModelInfo& InModel, float InScale, const FCyberlaneBodyLook& Look, FLoad Load);
  ~FCyberlaneBody();
  FCyberlaneBody(const FCyberlaneBody&) = delete;
  FCyberlaneBody& operator=(const FCyberlaneBody&) = delete;

  bool IsValid() const { return Actor.IsValid() && Mesh.IsValid(); }
  const FCyberlaneModelInfo& Model() const { return *ModelInfo; }

  /** Where it stands (Unreal world, on the ground) and where it faces (unit vector in map space). Turns at CyberlaneTurnRate. */
  void Place(const FVector& Ground, const cl::view::Vec2& Facing, float DeltaSeconds, bool bUplink = false);
  /** What it plays this frame. `Sequence` loads a clip of this model. */
  void Play(const FCyberlaneClipWish& Wish, float DeltaSeconds, TFunctionRef<UAnimSequence*(FName)> Sequence);
  /** Evaluates the current tracks into bone transforms now so effects in the same tick read this frame's sockets. */
  void RefreshPose();
  /** Advances SUDO's tail spinner bone (when present) and appends its joint turn. */
  void StepSpinner(float DeltaSeconds, cl::view::ActionKind Action, TArray<FCyberlaneJointTurn>& OutTurns);
  /** How it moves over the ground this frame (the pace of its walk, the view's travel direction): its standing feet hold the ground by it. Before Play. */
  void Walk(const FCyberlanePace& Pace, const cl::view::Vec2& Travel) { WalkPace = Pace; WalkTravel = FVector2D(Travel.x, Travel.y); }
  /** Layers over what it plays, from the next Play on (a structure's state clips, FCyberlaneClipTrack::bLayer). */
  void Overlay(const TArray<FCyberlaneClipTrack>& InLayers) { Layers = InLayers; }
  void SetShown(bool bShown);
  /**
   * The own Operative's ring (teamRing.ts with `own`): a line a third wider, a fainter wash, and outside it a ring of
   * four arcs in the own accent. Its quad grows by the span so that the arcs fit; the team ring keeps its size.
   */
  void SetOwn(bool bOwn);
  /** 0..1: how far a fallen body has gone into the ground (it sinks by its height and its ring goes). */
  void SetGone(float Gone) { GoneShare = Gone; }
  /** A hit landed: the body recoils from `From` (a map point) and its rim flares, larger when heavy (Figures.md 4.5). Every hit shows. */
  void Hit(const cl::view::Vec2& From, bool bHeavy);
  /** Turns a bone about the model's up axis (a structure's aim); radians. */
  void Aim(FName Bone, float YawRadians);
  /** Turns of single joints on top of what it plays, until the next call (Anim/JointTurn.h): the drawn fall, the springs. */
  void Turns(const TArray<FCyberlaneJointTurn>& InTurns);
  /** A light the body carries (a structure's team light), at a height in metres; 0 candela puts it out. */
  void Light(const FLinearColor& Colour, float Candela, float HeightMetres, float RangeMetres);
  /**
   * Its side changed after it was made (the Relay taken): the rim's colour and the drawn look's mark on every skin
   * and the ring's colour become the new look's at once. The ring's radius stays as made.
   */
  void SetLook(const FCyberlaneBodyLook& Look);
  /**
   * Its delivered lamps (the emissive texture) burn in this linear colour, strength included. The first call sets it;
   * a new colour is reached from the one shown over BlendSeconds (smoothstep), also when a blend is under way. A body
   * never told burns as delivered.
   */
  void Lamps(const FLinearColor& Colour, float DeltaSeconds, float BlendSeconds);
  /** World transform of a bone or socket of the leading mesh; false when it has none of that name. */
  bool Socket(FName Name, FTransform& Out) const;
  // The leading mesh as it is posed this frame, or nullptr: for the effects' afterimage, hit-stop and body push.
  USkeletalMeshComponent* LeadMesh() const { return Mesh.Get(); }
  /** The blend of the last Play (proofs read it). */
  const TArray<FCyberlaneClipTrack>& Playing() const { return Tracks; }

private:
  /** Binds the springs of the model anew (without history) while shown, none while hidden. */
  void RestartSprings();

  const FCyberlaneModelInfo* ModelInfo;
  float Scale = 1.f;
  float RingRadius = 0.f;
  TWeakObjectPtr<AActor> Actor;
  TWeakObjectPtr<USkeletalMeshComponent> Mesh;
  TWeakObjectPtr<UStaticMeshComponent> Ring;
  TWeakObjectPtr<UMaterialInstanceDynamic> RingSkin;
  float RingSpan = 1.f;
  bool bOwnRing = false;
  TWeakObjectPtr<UCyberlaneFigureAnimInstance> Anim;
  FCyberlaneClipDirector Director;
  TArray<FCyberlaneClipTrack> Tracks, Layers;
  TArray<TWeakObjectPtr<class UMaterialInstanceDynamic>> Skins;
  TWeakObjectPtr<class UPointLightComponent> Lamp;
  float RimBase = 0.f, GoneShare = 0.f, Height = 2.f;
  FLinearColor RimColour = FLinearColor::White;
  // The lamps' colour (Lamps): where a blend started, where it goes, what is shown, how far it is.
  FLinearColor LampFrom = FLinearColor::Black, LampTo = FLinearColor::Black, LampShown = FLinearColor::Black;
  float LampAge = 0.f;
  bool bLampsSet = false;
  float HitAge = 10.f, HitScale = 1.f;
  FVector2D HitFrom = FVector2D::ZeroVector;
  FVector LastGround = FVector::ZeroVector;
  bool bFlashed = false;
  bool bPlaced = false;
  bool bShown = true;
  float Yaw = 0.f;
  float SpinnerAngle = 0.f;
  bool bHasSpinner = false;
  // The walk's feet (Anim/FootPlant.h).
  FCyberlaneFootPlant Feet;
  FCyberlaneFootFrame FootFrame;
  FCyberlanePace WalkPace;
  FVector2D WalkTravel = FVector2D::ZeroVector;
  const FCyberlaneGait* Gait = nullptr;
  float GaitMirror = 1.f;
};
