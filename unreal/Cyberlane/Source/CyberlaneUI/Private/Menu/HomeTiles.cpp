// The seven entries of the menu: their titles, the small cards' notes and the panels they hold. It owns only the
// composition; MenuShell.cpp lays the entries out and opens their panels in the drawer.
// Design: docs/unreal/modules/ui/menus.md, sections HomeTiles.cpp and MenuShell.cpp.
// Browser reference: menu/shell.ts:23-63 and, for the Graphics tile, the same file in the browser client's graphics variant (57-72).
#include "MenuParts.h"
#include "MenuPieces.h"
#include "Shop/OrderTile.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace HomeTiles {

/** The Account tile's body: the account panel (with the queue card), then the figure for matchmaking. */
class SAccountTile final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SAccountTile) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& Context) {
    const FCyberlaneUiStyle& Style = *Context.Style;
    Account = CyberlaneMenu::MakeAccountPanel(Context);
    Picker = CyberlaneMenu::MakeFigurePicker(Context, CyberlaneMenu::EPicker::Matchmaking);
    const TSharedRef<STextBlock> Guests = CyberlaneMenu::Note(Context);
    Guests->SetText(INVTEXT("This server plays as guests only."));
    GuestsOnly = Guests;
    ChildSlot[
      SNew(SVerticalBox)
      + SVerticalBox::Slot().AutoHeight()[Guests]
      + SVerticalBox::Slot().AutoHeight()[Account.ToSharedRef()]
      + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S4, 0.f, 0.f)[Picker.ToSharedRef()]
    ];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::Frame& Frame = *Now.Frame;
    const bool bAccounts = Frame.account.available;
    // The picker for matchmaking: only when signed in and not in a room.
    const bool bPicker = bAccounts && Frame.account.signedIn && Frame.screen == cl::view::Screen::Home;
    GuestsOnly->SetVisibility(bAccounts ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
    Account->SetVisibility(bAccounts ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    Picker->SetVisibility(bPicker ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    if (bAccounts) Account->Update(Now);
    if (bPicker) Picker->Update(Now);
  }

  /** The hub's "Matchmaking" button opens the entry at the queue's mode select. */
  virtual void TakeFocus() override { Account->TakeFocus(); }

private:
  TSharedPtr<SCyberlaneMenuPart> Account, Picker;
  TSharedPtr<SWidget> GuestsOnly;
};

/** An entry; Note: the home model's worded note its small card shows, null for a settings entry (it has no card). */
FCyberlaneMenuTile Tile(const TCHAR* Id, const FText& Title, cl::view::Text cl::view::Home::* Note, TSharedPtr<SCyberlaneMenuPart> Body) {
  FCyberlaneMenuTile Made;
  Made.Id = Id;
  Made.Title = Title;
  if (Note) {
    Made.Note = [Note](const FCyberlaneUiContext& Context, FString& Out) {
      const cl::view::Text Worded = Context.Frame->home.*Note;
      const FUTF8ToTCHAR Wide(Worded.data(), static_cast<int32>(Worded.size()));
      Out.AppendChars(Wide.Get(), Wide.Length());
    };
  }
  Made.Body = MoveTemp(Body);
  return Made;
}

}  // namespace HomeTiles

TArray<FCyberlaneMenuTile> CyberlaneMenu::MakeTiles(FCyberlaneUiContext& Context) {
  using cl::view::Home;
  TArray<FCyberlaneMenuTile> Tiles;
  Tiles.Add(HomeTiles::Tile(TEXT("account"), INVTEXT("Account"), &Home::accountNote, SNew(HomeTiles::SAccountTile, Context)));
  Tiles.Add(MakeScriptsTile(Context));
  // The Build orders entry's body is the shop's (Shop/OrderTile.cpp): the saved orders, the auto-buy chooser, the editor's way in.
  Tiles.Add(HomeTiles::Tile(TEXT("orders"), INVTEXT("Build orders"), &Home::ordersNote, MakeOrderTile(Context)));
  Tiles.Add(HomeTiles::Tile(TEXT("sound"), INVTEXT("Sound"), nullptr, MakeSoundPanel(Context, false)));
  Tiles.Add(HomeTiles::Tile(TEXT("graphics"), INVTEXT("Graphics"), nullptr, MakeGraphicsPanel(Context, false)));
  Tiles.Add(HomeTiles::Tile(TEXT("settings"), INVTEXT("Settings"), nullptr, MakeSettingsPanel(Context, false)));
  Tiles.Add(HomeTiles::Tile(TEXT("keys"), INVTEXT("Keys"), nullptr, MakeKeyPanel(Context)));
  return Tiles;
}
