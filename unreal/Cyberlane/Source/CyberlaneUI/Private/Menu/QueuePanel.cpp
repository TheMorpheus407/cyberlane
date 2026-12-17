// The queue card inside the account panel: party, mode, search, the search's status, the last result.
// Design: docs/unreal/modules/ui/menus.md, section QueuePanel.cpp (and AccountPanel.cpp, "A card").
// Browser reference: account/panel.ts:259-306, account/matchmaking.ts, account/account.css:82-87, 124-126.
#include "MenuParts.h"
#include "MenuPieces.h"

#include "Common/SButton.h"
#include "Common/SField.h"
#include "Common/SPanel.h"
#include "Common/SSelect.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace QueuePanel {

constexpr int32 CodeLength = 6;
constexpr float FieldMinWidth = 160.f;
constexpr float SmallPrintPx = 11.f;
constexpr int32 ResultWeight = 700;

/** A paragraph of the card: small text that wraps. */
TSharedRef<STextBlock> Paragraph(const FCyberlaneUiContext& Context, const FLinearColor& Colour, float Px, int32 Weight = 400) {
  const TSharedRef<STextBlock> Block = CyberlaneMenu::Text(Context, Px, Weight, Colour);
  Block->SetAutoWrapText(true);
  return Block;
}

class SQueuePanel final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SQueuePanel) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext) {
    Context = &InContext;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const float Gap = Style.S2, Side = Style.S3;

    Warning = Paragraph(InContext, Style.CWarn, Style.TSmall);
    Warning->SetText(INVTEXT("This connection is not signed in. Reconnect after signing in."));
    Party.Block = Paragraph(InContext, Style.CInk, Style.TSmall);
    Status.Block = Paragraph(InContext, Style.CInk, Style.TSmall);
    Result = Paragraph(InContext, Style.CInk, Style.TSmall, ResultWeight);
    Result->SetVisibility(EVisibility::Collapsed);
    Error.Block = Paragraph(InContext, Style.CBad, Style.TSmall);
    const TSharedRef<STextBlock> SmallPrint = Paragraph(InContext, Style.CInk3, SmallPrintPx);
    SmallPrint->SetText(INVTEXT("A party stays on one team. The search starts with players of similar strength and widens while you wait. "
                                "Leaving a queue match before it ends counts as a defeat."));

    Flow.Lead = Style.S2;
    Flow.End = Style.S3;
    Flow.Add(Warning.ToSharedRef(), Style.S1, Style.S1, Side);
    Flow.Add(Party.Block.ToSharedRef(), Style.S1, Style.S1, Side);
    Flow.Add(SAssignNew(InPartyRow, SHorizontalBox)
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
        SAssignNew(Leave, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Leave party"))
          .OnClicked_Lambda([this] { Context->Send(cl::view::PartyLeave{}); })
      ], Gap, Gap, Side);
    Flow.Add(SAssignNew(NoPartyRow, SHorizontalBox)
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
        SAssignNew(Create, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Create a party"))
          .OnClicked_Lambda([this] { Context->Send(cl::view::PartyCreate{}); })
      ]
      + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(Gap, 0.f, 0.f, 0.f)[
        SNew(SBox).MinDesiredWidth(FieldMinWidth)[
          SAssignNew(Code, SCyberlaneField).Context(&InContext).HintText(INVTEXT("party code")).MaxLength(CodeLength)
        ]
      ]
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Gap, 0.f, 0.f, 0.f)[
        SAssignNew(Join, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Join"))
          .OnClicked_Lambda([this] {
            // The code goes out trimmed and in upper case.
            Context->Send(cl::view::PartyJoin{TCHAR_TO_UTF8(*Code->GetText().ToString().TrimStartAndEnd().ToUpper())});
          })
      ], Gap, Gap, Side);
    Flow.Add(SNew(SHorizontalBox)
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Mode, SCyberlaneSelect).Context(&InContext)]
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Gap, 0.f, 0.f, 0.f)[
        SAssignNew(Search, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Find a match"))
          .OnClicked_Lambda([this] {
            if (Caption == ECaption::Stop) Context->Send(cl::view::QueueSearch{false, {}});
            else Context->Send(cl::view::QueueSearch{true, ChosenMode()});
          })
      ], Gap, Gap, Side);
    Flow.Add(Status.Block.ToSharedRef(), Style.S1, Style.S1, Side);
    Flow.Add(Result.ToSharedRef(), Style.S1, Style.S1, Side);
    Flow.Add(Error.Block.ToSharedRef(), Style.S1, Style.S1, Side);
    Flow.Add(SmallPrint, Style.S1, Style.S1, Side);

    ChildSlot[
      SNew(SCyberlanePanel).Context(&InContext).Kind(ECyberlanePanelKind::Panel)[
        SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[SNew(SCyberlanePanelHead).Context(&InContext).Text(INVTEXT("Queue"))]
        + SVerticalBox::Slot().AutoHeight()[Flow.Box]
      ]
    ];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::Queue& Model = Now.Frame->queue;
    const cl::view::Account& Account = Now.Frame->account;
    // While an action of the account runs, every button of the panel is disabled.
    const bool bFree = !Account.busy && !Account.signingIn;

    Warning->SetVisibility(Account.connectionIsAccount ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
    Party.Show(Model.inParty ? Model.partyLine : cl::view::Text{});
    InPartyRow->SetVisibility(Model.inParty ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    NoPartyRow->SetVisibility(Model.inParty ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
    Leave->SetEnabled(bFree);
    Create->SetEnabled(bFree && !Model.searching);
    Join->SetEnabled(bFree && !Model.searching);

    ShowModes(Model.modes);
    Mode->SetEnabled(!Model.searching);
    const ECaption Wanted = Model.searching ? ECaption::Stop : Model.leaderSearches ? ECaption::Leader : ECaption::Find;
    if (Wanted != Caption) {
      Caption = Wanted;
      Search->SetText(Wanted == ECaption::Stop ? INVTEXT("Stop searching") : Wanted == ECaption::Leader ? INVTEXT("The leader starts the search") : INVTEXT("Find a match"));
    }
    Search->SetEnabled(bFree && (Model.searching || (!Model.leaderSearches && Account.connectionIsAccount && !Model.modes.empty())));

    Status.Show(Model.searching ? Model.status : cl::view::Text{});
    if (ResultKept.Set(Model.lastResult)) {
      Result->SetText(FText::FromString(TEXT("Last match: ") + ResultKept.Get().ToString()));
      Result->SetVisibility(Model.lastResult.empty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
    }
    Error.Show(Model.error);
    Flow.Settle();
  }

  virtual void TakeFocus() override { Mode->TakeFocus(); }

private:
  /** What the search button says. */
  enum class ECaption : uint8 { Find, Leader, Stop };

  /**
   * The mode select. The view lists the queues; which one a search will ask for is the select's own state, as it was
   * the browser panel's (no intent carries it before the search). It follows the view where the view names a choice,
   * and starts at the first queue.
   */
  void ShowModes(cl::view::List<cl::view::Choice> Choices) {
    bool bSame = ModeIds.Num() == static_cast<int32>(Choices.size());
    for (int32 I = 0; bSame && I < ModeIds.Num(); ++I) bSame = ModeIds[I] == Choices[I].id && ModeLabels[I] == Choices[I].label;
    const int32 Named = CyberlaneMenu::SelectedIndex(Choices);
    if (!bSame) {
      const std::string Kept = ChosenMode();
      ModeIds.Reset();
      ModeLabels.Reset();
      TArray<FText> Options;
      for (const cl::view::Choice& Choice : Choices) {
        ModeIds.Emplace(Choice.id);
        ModeLabels.Emplace(Choice.label);
        Options.Add(CyberlaneUiText::Text(Choice.label));
      }
      Mode->SetOptions(Options);
      int32 Index = Named != INDEX_NONE ? Named : ModeIds.IndexOfByKey(Kept);
      if (Index == INDEX_NONE && !ModeIds.IsEmpty()) Index = 0;
      Mode->SetSelectedIndex(Index);
    } else if (Named != ViewNamed && Named != INDEX_NONE) {
      Mode->SetSelectedIndex(Named);
    }
    ViewNamed = Named;
  }

  /** The id of the mode the select shows; empty without one. */
  std::string ChosenMode() const {
    const int32 Index = Mode->GetSelectedIndex();
    return ModeIds.IsValidIndex(Index) ? ModeIds[Index] : std::string();
  }

  FCyberlaneUiContext* Context = nullptr;
  CyberlaneMenu::FFlow Flow;
  TSharedPtr<STextBlock> Warning, Result;
  TSharedPtr<SHorizontalBox> InPartyRow, NoPartyRow;
  TSharedPtr<SCyberlaneButton> Leave, Create, Join, Search;
  TSharedPtr<SCyberlaneField> Code;
  TSharedPtr<SCyberlaneSelect> Mode;
  CyberlaneMenu::FViewText Party, Status, Error;
  CyberlaneUiText::FKept ResultKept;
  TArray<std::string> ModeIds, ModeLabels;
  int32 ViewNamed = INDEX_NONE;
  ECaption Caption = ECaption::Find;
};

}  // namespace QueuePanel

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeQueuePanel(FCyberlaneUiContext& Context) {
  return SNew(QueuePanel::SQueuePanel, Context);
}
