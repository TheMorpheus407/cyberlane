// The Local network drawer's body: a game in the local network. "Host a game", the host's address with "Connect",
// the games heard in the network, and the lines that say what is going on or why it did not work.
// New with the engine's game (no browser reference); the view is cl::view::Lan (native/client/session/lan.h).
// One column, every control under its label.
#include "MenuParts.h"
#include "MenuPieces.h"

#include "Common/SButton.h"
#include "Common/SField.h"
#include "Common/SPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace LanRail {

constexpr int32 AddressLength = 64;
constexpr int32 GamesShown = 3;

/** A control with its label above it (`lobby-field`: gap 4 px). */
TSharedRef<SWidget> Labelled(const FCyberlaneUiContext& Context, const FText& Label, const TSharedRef<SWidget>& Control) {
  return SNew(SVerticalBox)
    + SVerticalBox::Slot().AutoHeight()[CyberlanePanel::Label(Context, Label)]
    + SVerticalBox::Slot().AutoHeight().Padding(0.f, Context.Style->S1, 0.f, 0.f)[Control];
}

class SLanRail final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SLanRail) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext) {
    Context = &InContext;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    Error.Block = CyberlaneMenu::Text(InContext, Style.TSmall, 600, Style.CBad);
    Error.Block->SetAutoWrapText(true);
    Notice.Block = CyberlaneMenu::Text(InContext, Style.TSmall, 600, Style.CWarn);
    Notice.Block->SetAutoWrapText(true);
    Status.Block = CyberlaneMenu::Note(InContext);
    None = CyberlaneMenu::Note(InContext);
    None->SetText(INVTEXT("None found yet."));

    const TSharedRef<SVerticalBox> Games = SNew(SVerticalBox)
      + SVerticalBox::Slot().AutoHeight()[SNew(SBox).MinDesiredHeight(Style.HControl).VAlign(VAlign_Center)[None.ToSharedRef()]];
    for (int32 Index = 0; Index < GamesShown; ++Index) {
      Games->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, Index == 0 ? 0.f : Style.S2, 0.f, 0.f)[
        SAssignNew(Game[Index], SCyberlaneButton).Context(&InContext)
          .OnClicked_Lambda([this, Index] { Context->Send(cl::view::LanJoin{GameAddress[Index]}); })
      ];
    }

    ChildSlot[
      SNew(SVerticalBox)
      + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[
        SAssignNew(Host, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Host a game"))
          .OnClicked_Lambda([this] { Context->Send(cl::view::LanHost{}); })
      ]
      // Join by address.
      + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S4, 0.f, 0.f)[Labelled(InContext, INVTEXT("Host's address"),
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f)[
          SAssignNew(Address, SCyberlaneField).Context(&InContext).MaxLength(AddressLength).IsMono(true)
            .OnTextChanged_Lambda([this](const FText& Text) { Context->Send(cl::view::LanAddress{TCHAR_TO_UTF8(*Text.ToString())}); })
            .OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type How) {
              // Enter in the address field joins.
              if (How == ETextCommit::OnEnter && Join->IsEnabled()) Context->Send(cl::view::LanJoin{});
            })
        ]
        + SHorizontalBox::Slot().AutoWidth().Padding(Style.S2, 0.f, 0.f, 0.f)[
          SAssignNew(Join, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Connect"))
            .OnClicked_Lambda([this] { Context->Send(cl::view::LanJoin{}); })
        ]
        + SHorizontalBox::Slot().AutoWidth().Padding(Style.S2, 0.f, 0.f, 0.f)[
          SAssignNew(Cancel, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Cancel")).Variant(ECyberlaneButtonVariant::Ghost)
            .OnClicked_Lambda([this] { Context->Send(cl::view::LanLeave{}); })
        ])]
      // The games heard in the network.
      + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S4, 0.f, 0.f)[Labelled(InContext, INVTEXT("Games in this network"), Games)]
      + SVerticalBox::Slot().AutoHeight()[
        SAssignNew(Lines, SBox).Padding(FMargin(0.f, Style.S4, 0.f, 0.f))[
          SNew(SVerticalBox)
          + SVerticalBox::Slot().AutoHeight()[Status.Block.ToSharedRef()]
          + SVerticalBox::Slot().AutoHeight()[Notice.Block.ToSharedRef()]
          + SVerticalBox::Slot().AutoHeight()[Error.Block.ToSharedRef()]
        ]
      ]
    ];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::Lan& Model = Now.Frame->lan;
    const bool bOff = Model.state == cl::view::LanState::Off;
    const bool bTrying = Model.state == cl::view::LanState::Starting || Model.state == cl::view::LanState::Joining;
    if (!bShown || Model.port != ShownPort) {
      ShownPort = Model.port;
      Address->SetHintText(FText::FromString(FString::Printf(TEXT("192.168.1.20:%d"), Model.port)));
    }
    // The field shows the view's text, except while the player types in it: the view answers a frame later.
    const bool bFree = !Address->HasFieldFocus();
    if ((AddressKept.Set(Model.address) || bFree != bWasFree) && bFree) Address->SetText(AddressKept.Get());
    bWasFree = bFree;
    Host->SetEnabled(bOff && Model.available && !Now.Frame->home.searching);
    Join->SetEnabled(bOff && !Now.Frame->home.searching);
    Address->SetEnabled(bOff);
    Cancel->SetVisibility(bTrying ? EVisibility::Visible : EVisibility::Collapsed);
    if (!bShown || (Model.state == cl::view::LanState::Starting) != bShownStarting) {
      bShownStarting = Model.state == cl::view::LanState::Starting;
      Host->SetText(bShownStarting ? FText::FromString(TEXT("Starting…")) : INVTEXT("Host a game"));
    }

    const int32 Count = FMath::Min<int32>(GamesShown, static_cast<int32>(Model.games.size()));
    None->SetVisibility(Count == 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    for (int32 Index = 0; Index < GamesShown; ++Index) {
      if (Index >= Count) {
        Game[Index]->SetVisibility(EVisibility::Collapsed);
        continue;
      }
      const cl::view::LanGame& Found = Model.games[Index];
      Game[Index]->SetVisibility(EVisibility::Visible);
      Game[Index]->SetEnabled(bOff && Found.joinable);
      GameAddress[Index].assign(Found.address);
      GameLine[Index].clear();
      GameLine[Index].append("Join ").append(Found.name).append(" · ").append(Found.line);
      if (GameKept[Index].Set(GameLine[Index])) Game[Index]->SetText(GameKept[Index].Get());
    }

    Status.Show(Model.status);
    Notice.Show(Model.notice);
    Error.Show(Model.error);
    Lines->SetVisibility(Model.status.empty() && Model.notice.empty() && Model.error.empty() ? EVisibility::Collapsed
                                                                                               : EVisibility::SelfHitTestInvisible);
    bShown = true;
  }

private:
  FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<SBox> Lines;
  TSharedPtr<SCyberlaneField> Address;
  TSharedPtr<SCyberlaneButton> Host, Join, Cancel;
  TSharedPtr<SCyberlaneButton> Game[GamesShown];
  std::string GameAddress[GamesShown], GameLine[GamesShown];
  CyberlaneUiText::FKept GameKept[GamesShown];
  TSharedPtr<STextBlock> None;
  CyberlaneMenu::FViewText Status, Notice, Error;
  CyberlaneUiText::FKept AddressKept;
  int32 ShownPort = -1;
  bool bShown = false, bWasFree = false, bShownStarting = false;
};

}  // namespace LanRail

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeLanRail(FCyberlaneUiContext& Context) {
  return SNew(LanRail::SLanRail, Context);
}
