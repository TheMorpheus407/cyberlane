/** World UI subsystem from docs/unreal/modules/UI.md, section 3, and ui/tokens.md, section ScreenHost.
 * The screen host follows the layer order in C/game/game.ts:578-589 and the Escape handling in C/game/game.ts:1978-1985.
 */
#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/SharedPointer.h"
#include "CyberlaneUiContext.h"
#include "CyberlaneUISubsystem.generated.h"

/** Owns the world's registered screens and their shared context. */
class FCyberlaneScreenHost;

/**
 * Shows HUD, shop, menus and the loading screen from the frame's models and sends the player's intents.
 * CyberlaneGame calls ApplyFrame once per drawn frame, after the client advanced, in the order
 * World, Figures, Fx, Audio, UI. The frame and the events are valid only during the call.
 */
UCLASS()
class CYBERLANEUI_API UCyberlaneUISubsystem : public UWorldSubsystem {
  GENERATED_BODY()
public:
  /** Starts the host on the first call and applies the frame to its screens. */
  void ApplyFrame(const cl::view::Frame& Frame);
  /** Stores the hooks in Context().Hooks when the match subsystem starts. */
  void Bind(FCyberlaneUiHooks Hooks);
  /** The shared context that every screen receives. */
  FCyberlaneUiContext& Context();
  /** Returns whether the in-match menu is open. */
  bool IsMenuOpen() const;
  /** Sets the in-match menu's open state. Opening the menu closes the help. */
  void SetMenuOpen(bool bOpen);
  /** Closes the help if open, otherwise the script panel if open. Returns true if either was closed. */
  bool CloseOnEscape();
  /** Stops the host, removing its root from the viewport and dropping its widgets. */
  virtual void Deinitialize() override;

private:
  /** The world's screen host, started on the first ApplyFrame. */
  // A shared pointer where the sheet says unique: it takes the forward-declared class without this class declaring
  // its constructors and destructor out of line (a unique pointer's deleter needs the complete type in every file
  // that includes this header, the generated one too). One owner, never copied.
  TSharedPtr<FCyberlaneScreenHost> Host;
};
