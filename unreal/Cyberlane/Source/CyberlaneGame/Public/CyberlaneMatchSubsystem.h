#pragma once
#include <memory>

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "client/view/client.h"
#include "CyberlaneMatchSubsystem.generated.h"

class ACyberlaneCameraRig;
class FCyberlaneMatchInput;
struct FCyberlaneMatchParts;

/**
 * The frame (Game.md, section 4). Once per drawn frame, with the client the game instance owns
 * (UCyberlaneClientSubsystem):
 *   1. input since the last frame becomes intents, in the order it happened;
 *   2. the client advances;
 *   3. the flow has ready what the frame's screen needs;
 *   4. World, 5. Figures, 6. Fx take the frame;
 *   7. the camera follows or pans and is applied;
 *   8. Audio, 9. UI take the frame.
 * It runs before the world's actors and components tick (FWorldDelegates::OnWorldPreActorTick): a skeletal mesh
 * evaluates its animation in the same frame with the tracks and the transform this frame gave it, so a pose is never
 * drawn a frame behind its body, and a camera or an effect that ticks sees this frame's bodies.
 * No other Unreal file advances the client. Without a client (a still of a staged scene) nothing of this runs and
 * whoever made the rig drives it.
 */
UCLASS()
class CYBERLANEGAME_API UCyberlaneMatchSubsystem : public UWorldSubsystem {
  GENERATED_BODY()
public:
  UCyberlaneMatchSubsystem();
  virtual ~UCyberlaneMatchSubsystem() override;

  bool HasClient() const;
  /** The frame of the last advance; only valid while HasClient(). */
  const cl::view::Frame& Frame() const;
  /** Something the player or a screen did; reaches the client at once and is logged with -CyberlaneLogIntents. */
  void Send(const cl::view::Intent& Intent);
  /** The screens of CyberlaneUI draw the match (HUD, shop). -CyberlaneStandIn: the stand-in of rectangles and text draws it instead, with its keyboard shop. */
  static bool UsesScreens();

  /** The match camera of this world (made on first use). */
  ACyberlaneCameraRig* Rig();
  /** The player's raw input goes in here (the player controller, a script of inputs). */
  FCyberlaneMatchInput& Input();
  /** A script of inputs is driving (-CyberlaneInput=<file>): the real pointer is ignored. */
  bool IsScripted() const;
  bool IsWorldBuilt() const;
  /** A match is played, nothing is open over it and the setting mouseCapture is on: the pointer stays in the window. */
  bool WantsPointerHeld() const;
  const TCHAR* CameraModeName() const;
  /** The camera starts on the own Operative again (a jump in a replay). */
  void ResetCamera();

  virtual void Initialize(FSubsystemCollectionBase& Collection) override;
  virtual void Deinitialize() override;
  /** One frame (the order above). The world calls it before its actors tick. */
  void Tick(float DeltaSeconds);
  virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

private:
  UPROPERTY() TObjectPtr<ACyberlaneCameraRig> CameraRig;
  FCyberlaneMatchParts* Parts = nullptr;
  FDelegateHandle BeforeActors;
};
