// How the files of Private/Menu reach each other: every file defines one part of a screen and offers it through
// one factory declared here; its widget class stays in its own file. A screen registers itself (MenuShell.cpp,
// LoadingScreen.cpp) and builds its parts once; the widget that holds a part updates it.
// Design: docs/unreal/modules/ui/menus.md (one section per file) and docs/unreal/modules/UI.md, section 3.
#pragma once

#include "CoreMinimal.h"
#include "Delegates/Delegate.h"
#include "Widgets/SCompoundWidget.h"
#include "client/view/screens.h"

struct FCyberlaneUiContext;

/**
 * A part of a screen. It is built once with the context (which outlives it) and shows nothing of the game until its
 * first Update. Update is called by the widget that holds the part, once per frame while the part can be seen and
 * Context.Frame is set: the part takes from the frame what it shows, changes its widgets only where the frame
 * differs from what they show, and keeps no pointer into the frame.
 */
class SCyberlaneMenuPart : public SCompoundWidget {
public:
  virtual void Update(const FCyberlaneUiContext& Context) = 0;
  /** Puts the keyboard focus on the control the part is entered through; a part without one does nothing. */
  virtual void TakeFocus() {}
};

/**
 * One entry of the menu (ui/menus.md, MenuShell.cpp): a small card or a settings button of the hub, and a button of
 * the room's row; it opens its body in the drawer at the right.
 */
struct FCyberlaneMenuTile {
  /** Stable name of the entry ("account", "scripts", "sound", "settings", "graphics", "keys", "orders"). */
  FName Id;
  FText Title;
  /**
   * Writes the small card's note of this frame into Out (kept by the caller, so nothing is allocated per frame).
   * Called every frame the card is seen: an entry also updates its Extra in it. Null for an entry without a card.
   */
  TFunction<void(const FCyberlaneUiContext& Context, FString& Out)> Note;
  /** A widget of the small card after the note (the Scripts entry's level badge); may be null. */
  TSharedPtr<SWidget> Extra;
  /** The body the drawer shows and updates while it is open. */
  TSharedPtr<SCyberlaneMenuPart> Body;
};

namespace CyberlaneMenu {

/** The body of the Local network drawer: host a game, join one by address or from the list (LanRail.cpp). */
TSharedRef<SCyberlaneMenuPart> MakeLanRail(FCyberlaneUiContext& Context);

// ---- The menu's entries (HomeTiles.cpp composes them; each panel's own file makes its body).
/** The seven entries. */
TArray<FCyberlaneMenuTile> MakeTiles(FCyberlaneUiContext& Context);
/** The Scripts tile with its note and level badge (ScriptsPanel.cpp). */
FCyberlaneMenuTile MakeScriptsTile(FCyberlaneUiContext& Context);
TSharedRef<SCyberlaneMenuPart> MakeAccountPanel(FCyberlaneUiContext& Context);
/** The queue card inside the account panel; TakeFocus goes to its mode select. */
TSharedRef<SCyberlaneMenuPart> MakeQueuePanel(FCyberlaneUiContext& Context);
/** The four settings panels. bInMatch: the form the in-match menu shows (Hud/InMatchMenu.cpp builds them too). */
TSharedRef<SCyberlaneMenuPart> MakeSettingsPanel(FCyberlaneUiContext& Context, bool bInMatch);
TSharedRef<SCyberlaneMenuPart> MakeSoundPanel(FCyberlaneUiContext& Context, bool bInMatch);
TSharedRef<SCyberlaneMenuPart> MakeGraphicsPanel(FCyberlaneUiContext& Context, bool bInMatch);
TSharedRef<SCyberlaneMenuPart> MakeKeyPanel(FCyberlaneUiContext& Context);

// ---- Room (Room.cpp and its parts).
/** The room's layout. Shelf: the row of the menu's entries (MenuShell.cpp), placed under the figure picker. */
TSharedRef<SCyberlaneMenuPart> MakeRoom(FCyberlaneUiContext& Context, TSharedRef<SWidget> Shelf);
TSharedRef<SCyberlaneMenuPart> MakeRoomSetup(FCyberlaneUiContext& Context);
TSharedRef<SCyberlaneMenuPart> MakeRoomTeams(FCyberlaneUiContext& Context);
/** Which picker of the frame a figure picker shows. */
enum class EPicker : uint8 { Room, Matchmaking };
TSharedRef<SCyberlaneMenuPart> MakeFigurePicker(FCyberlaneUiContext& Context, EPicker Which);
/** The featured figure beside the grid; it reads the same picker of the frame. */
TSharedRef<SCyberlaneMenuPart> MakeFigureStage(FCyberlaneUiContext& Context, EPicker Which);

// ---- Loading (LoadingCard.cpp; LoadingScreen.cpp holds the cards).
/** How many seats a team has decides a card's size (ui/menus.md, LoadingCard.cpp). */
class SCyberlaneLoadingCard : public SCompoundWidget {
public:
  /** Shows the seat; Phase decides nothing here (the view words the label), PerTeam the size rule. */
  virtual void Show(const FCyberlaneUiContext& Context, const cl::view::LoadingSeat& Seat, int32 PerTeam) = 0;
};
TSharedRef<SCyberlaneLoadingCard> MakeLoadingCard(FCyberlaneUiContext& Context);

}  // namespace CyberlaneMenu
