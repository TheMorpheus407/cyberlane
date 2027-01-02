/** Screen layers, visibility and open states from docs/unreal/modules/ui/tokens.md, section ScreenHost.
 * Browser reference: packages/client/src/game/game.ts, lines 578-589 and 1978-1985.
 */
#pragma once
#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Containers/Array.h"
#include "Templates/SharedPointer.h"
#include "Templates/Tuple.h"
#include "UObject/WeakObjectPtrTemplates.h"

/** Root overlay with one slot per registered screen. */
class SOverlay;
/** Widget made by a registered screen's factory. */
class SWidget;
/** Game viewport to which the root is added. */
class UGameViewportClient;
/** World whose viewport hosts the screens. */
class UWorld;

namespace cl::view {
/** Current frame used by the screens' visibility tests. */
struct Frame;
}  // namespace cl::view

/** Hosts registered screens in layer order and owns their shared interface state. */
class FCyberlaneScreenHost {
public:
  /** Makes each registered screen once with the context, and all of them anew when the language changed since: a
   * screen says its own texts when it is built. Adds their root overlay to the world's
   * game viewport at z-order 0, with slots sorted by layer then alphabetically by id.
   * A world without a game viewport gets no root.
   */
  void Start(UWorld& World);

  /** Removes the root from the viewport and drops the widgets. */
  void Stop();

  /** Sets the context's frame, local viewport size in Slate units and style, and updates scale
   * for the viewport and camera distance. Clears all open states outside a match and closes help
   * while the shop is open. Sets slots to SelfHitTestInvisible or Collapsed according to Shown(Frame),
   * invalidates the root for painting and clears the context's frame pointer before returning.
   */
  void Apply(const cl::view::Frame& Frame);

  /** Closes help if open, otherwise the script panel if open. Returns true if either was closed. */
  bool CloseOnEscape();

  /** Shared context passed to each registered screen. */
  FCyberlaneUiContext& Context();

private:
  /** Shared screen context, including the interface's open states. */
  FCyberlaneUiContext Ctx;
  /** Root overlay through which screen controls receive pointer events. */
  TSharedPtr<SOverlay> Root;
  /** Registered screen ids and widgets in overlay slot order. */
  TArray<TPair<FName, TSharedRef<SWidget>>> Screens;
  /** World's game viewport that holds the root overlay. */
  TWeakObjectPtr<UGameViewportClient> Viewport;
  /** CyberlaneWords::Revision() when the screens were made. */
  uint32 WordsRevision = 0;
  /** The start's one log line (screens, size, scale) is written. */
  bool bSaidGround = false;
};
