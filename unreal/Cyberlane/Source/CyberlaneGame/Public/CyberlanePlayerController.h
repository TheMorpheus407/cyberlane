#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "CyberlanePlayerController.generated.h"

namespace cl::view {
struct Frame;
}

/**
 * The player's hands: every key and button goes, as it arrives, to the input of the frame
 * (UCyberlaneMatchSubsystem::Input, Private/Input/MatchInput), and the pointer's place once per frame. The cursor
 * is shown; nothing here decides what a key means.
 */
UCLASS()
class CYBERLANEGAME_API ACyberlanePlayerController : public APlayerController {
  GENERATED_BODY()
public:
  ACyberlanePlayerController();
  virtual bool InputKey(const FInputKeyEventArgs& Params) override;
  virtual void PlayerTick(float DeltaTime) override;

private:
  bool bHeld = false;
};

/**
 * Plain stand-ins for the screens the interface fills (Private/Flow/StandInScreens.cpp): the menu, loading
 * with every seat's progress and the countdown, a line of state in the match, the menu over the match, the result.
 * White text, nothing more: each is replaced by a screen of CyberlaneUI and then no longer drawn here.
 */
UCLASS()
class CYBERLANEGAME_API ACyberlaneStandInHUD : public AHUD {
  GENERATED_BODY()
public:
  virtual void DrawHUD() override;

private:
  /** The match as plain bars and text until the HUD of UI.md stands: bars over units, the hits' numbers, the own meters, the Program slots. */
  void DrawMatchStandIn(const cl::view::Frame& F, class UCyberlaneMatchSubsystem& Match, float W, float H, float S);
  /** The open shop as lines of text over the match: the view's rows, the keyboard's cursor (FCyberlaneMatchInput::ShopStandInKey). */
  void DrawShopStandIn(const cl::view::Frame& F, const class FCyberlaneMatchInput& Input, float W, float H, float S);
};
