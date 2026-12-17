// The body of the Account tile: who is signed in, the tiers, the single-passkey warning, sign-in through the system
// browser and sign-out, the queue card, and folded away the name, the passkeys, rating and history, and the data.
// Design: docs/unreal/modules/ui/menus.md, section AccountPanel.cpp ("In the game" over "The browser's layout").
// Browser reference: account/panel.ts (layout "lobby"), account/account.css.
#include "MenuParts.h"
#include "MenuPieces.h"

#include "Common/SButton.h"
#include "Common/SField.h"
#include "Common/SFold.h"
#include "Common/SPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace AccountPanel {

constexpr int32 NameLength = 16;
constexpr float FieldMinWidth = 160.f;
constexpr float SmallPrintPx = 11.f;
constexpr int32 BoldWeight = 700;
constexpr float ListRowHeight = 30.f, ListRowPadding = 2.f, RuleHeight = 1.f;
constexpr float FoldSummaryHeight = 32.f, FoldSignWidth = 14.f;

/** The recovery notice: shown before an account is made and next to the passkey list. */
FText RecoveryNotice() {
  return INVTEXT("Your account is its passkey and nothing else. This server knows no e-mail address, no password and no name of yours, "
                 "so there is no reset and no support desk that could let you back in: if every passkey of the account is lost, the "
                 "account is lost for good. Add a second passkey on another device or a security key, and keep it somewhere else.");
}

/** A paragraph of the panel: text that wraps. */
TSharedRef<STextBlock> Paragraph(const FCyberlaneUiContext& Context, const FLinearColor& Colour, const FText& Words = FText::GetEmpty()) {
  const TSharedRef<STextBlock> Block = CyberlaneMenu::Text(Context, Context.Style->TSmall, 400, Colour);
  Block->SetAutoWrapText(true);
  Block->SetText(Words);
  return Block;
}

/** Small print (`.acc-small`). */
TSharedRef<STextBlock> SmallPrint(const FCyberlaneUiContext& Context, const FText& Words = FText::GetEmpty()) {
  const TSharedRef<STextBlock> Block = CyberlaneMenu::Text(Context, SmallPrintPx, 400, Context.Style->CInk3);
  Block->SetAutoWrapText(true);
  Block->SetText(Words);
  return Block;
}

/** Bold text of the panel: one size up. */
TSharedRef<STextBlock> Bold(const FCyberlaneUiContext& Context) {
  return CyberlaneMenu::Text(Context, Context.Style->TBody, BoldWeight, Context.Style->CInk);
}

/** A hairline across the card. */
TSharedRef<SWidget> Rule() {
  return SNew(SBox).HeightOverride(RuleHeight)[
    SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
      return CyberlaneUiBrushes::Fill(Paint, FCyberlaneUiStyle::Get().CLine);
    })
  ];
}

/** A card: the cut panel with its heading across the top and the flow under it. */
TSharedRef<SWidget> Card(const FCyberlaneUiContext& Context, const FText& Title, CyberlaneMenu::FFlow& Flow) {
  Flow.Lead = Context.Style->S2;
  Flow.End = Context.Style->S3;
  return SNew(SCyberlanePanel).Context(&Context).Kind(ECyberlanePanelKind::Panel)[
    SNew(SVerticalBox)
    + SVerticalBox::Slot().AutoHeight()[SNew(SCyberlanePanelHead).Context(&Context).Text(Title)]
    + SVerticalBox::Slot().AutoHeight()[Flow.Box]
  ];
}

/** A second heading inside a card: across the card's width, with a line above it too. */
void AddHeading(const FCyberlaneUiContext& Context, CyberlaneMenu::FFlow& Flow, const FText& Title) {
  Flow.Add(SNew(SVerticalBox)
    + SVerticalBox::Slot().AutoHeight()[Rule()]
    + SVerticalBox::Slot().AutoHeight()[SNew(SCyberlanePanelHead).Context(&Context).Text(Title)],
    Context.Style->S3, Context.Style->S2, 0.f);
}

void AddParagraph(const FCyberlaneUiContext& Context, CyberlaneMenu::FFlow& Flow, const TSharedRef<SWidget>& Widget) {
  Flow.Add(Widget, Context.Style->S1, Context.Style->S1, Context.Style->S3);
}

/** A row of controls (`.acc-row`). */
void AddRow(const FCyberlaneUiContext& Context, CyberlaneMenu::FFlow& Flow, const TSharedRef<SWidget>& Widget) {
  Flow.Add(Widget, Context.Style->S2, Context.Style->S2, Context.Style->S3);
}

/** A row of a list (`.acc-list li`): at least 30 px high, a hairline above every row but the first. */
TSharedRef<SWidget> ListRow(bool bFirst, const TSharedRef<SWidget>& Cells) {
  const TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
  if (!bFirst) Column->AddSlot().AutoHeight()[Rule()];
  Column->AddSlot().FillHeight(1.f).VAlign(VAlign_Center).Padding(0.f, ListRowPadding)[Cells];
  return SNew(SBox).MinDesiredHeight(ListRowHeight)[Column];
}

/** The account's name in bold with what stands before it and, while the name is the generated one, after it. */
struct FNameLine {
  TSharedPtr<SHorizontalBox> Row;
  CyberlaneMenu::FViewText Name;
  TSharedPtr<STextBlock> WhileGenerated;

  void Make(const FCyberlaneUiContext& Context, const FText& Before, const FText& After) {
    Name.Block = Bold(Context);
    Name.bCollapseWhenEmpty = false;
    Row = SNew(SHorizontalBox);
    // The parts are single lines, so that the spaces at their ends keep their width.
    const auto Plain = [&Context](const FText& Words) {
      const TSharedRef<STextBlock> Block = CyberlaneMenu::Text(Context, Context.Style->TSmall, 400, Context.Style->CInk);
      Block->SetText(Words);
      return Block;
    };
    if (!Before.IsEmpty()) Row->AddSlot().AutoWidth().VAlign(VAlign_Bottom)[Plain(Before)];
    Row->AddSlot().AutoWidth().VAlign(VAlign_Bottom)[Name.Block.ToSharedRef()];
    WhileGenerated = Plain(After);
    Row->AddSlot().AutoWidth().VAlign(VAlign_Bottom)[WhileGenerated.ToSharedRef()];
  }

  void Show(const cl::view::Account& Model) {
    Name.Show(Model.name);
    WhileGenerated->SetVisibility(Model.nameGenerated ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
  }
};

/** The legal links, when the server names them. */
struct FLegal {
  TSharedPtr<SHorizontalBox> Row;
  TSharedPtr<STextBlock> Privacy, Between, Imprint;

  void Make(const FCyberlaneUiContext& Context) {
    const FCyberlaneUiStyle& Style = *Context.Style;
    Row = SNew(SHorizontalBox)
      + SHorizontalBox::Slot().AutoWidth()[SAssignNew(Privacy, STextBlock).Font(Style.Text(SmallPrintPx)).ColorAndOpacity(Style.CAccent).Text(INVTEXT("Privacy notice"))]
      + SHorizontalBox::Slot().AutoWidth()[SAssignNew(Between, STextBlock).Font(Style.Text(SmallPrintPx)).ColorAndOpacity(Style.CInk3).Text(FText::FromString(TEXT(" · ")))]
      + SHorizontalBox::Slot().AutoWidth()[SAssignNew(Imprint, STextBlock).Font(Style.Text(SmallPrintPx)).ColorAndOpacity(Style.CAccent).Text(INVTEXT("Operator (Impressum)"))];
  }

  void Show(const cl::view::Account& Model) {
    const bool bPrivacy = !Model.privacyUrl.empty(), bImprint = !Model.imprintUrl.empty();
    Row->SetVisibility(bPrivacy || bImprint ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    Privacy->SetVisibility(bPrivacy ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    Between->SetVisibility(bPrivacy && bImprint ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    Imprint->SetVisibility(bImprint ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
  }
};

class SAccountPanel final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SAccountPanel) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext) {
    Context = &InContext;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    Message.Block = Paragraph(InContext, Style.COk);
    Queue = CyberlaneMenu::MakeQueuePanel(InContext);

    const TSharedRef<STextBlock> Sign = SNew(STextBlock).Font(Style.Label()).ColorAndOpacity(Style.CAccent).Text(INVTEXT("+"));
    MoreSign = Sign;
    ChildSlot[
      SNew(SVerticalBox)
      // The message line stands above all cards.
      + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S1, 0.f, Style.S1 + Style.S3)[Message.Block.ToSharedRef()]
      + SVerticalBox::Slot().AutoHeight()[SAssignNew(SignedOut, SBox)[MakeSignedOut(InContext)]]
      + SVerticalBox::Slot().AutoHeight()[
        SAssignNew(SignedIn, SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[MakeHeader(InContext)]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S3, 0.f, 0.f)[Queue.ToSharedRef()]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S3, 0.f, 0.f)[
          SAssignNew(More, SCyberlaneFold).Context(&InContext)
            .OnOpenChanged_Lambda([this](bool bOpen) { MoreSign->SetText(bOpen ? INVTEXT("-") : INVTEXT("+")); })
            .Summary()[
              SNew(SBox).MinDesiredHeight(FoldSummaryHeight).VAlign(VAlign_Center)[
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(FoldSignWidth)[Sign]]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
                  SNew(STextBlock).Font(Style.Label()).ColorAndOpacity(Style.CInk2)
                    .Text(CyberlaneUiText::Upper(INVTEXT("Name, passkeys, history and your data")))
                ]
              ]
            ]
            [
              SNew(SVerticalBox)
              + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S3, 0.f, 0.f)[MakeNameCard(InContext)]
              + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S3, 0.f, 0.f)[MakePasskeyCard(InContext)]
              + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S3, 0.f, 0.f)[MakeRecordCard(InContext)]
              + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S3, 0.f, 0.f)[MakeDataCard(InContext)]
            ]
        ]
      ]
    ];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::Frame& Frame = *Now.Frame;
    const cl::view::Account& Model = Frame.account;
    const bool bIn = Model.available && Model.signedIn, bOut = Model.available && !Model.signedIn;
    // While an action runs or the browser is awaited, every button of the panel is disabled.
    const bool bFree = !Model.busy && !Model.signingIn;

    if (Message.Show(Model.message) || Model.messageBad != bMessageBad) {
      bMessageBad = Model.messageBad;
      Message.Block->SetColorAndOpacity(Model.messageBad ? Now.Style->CBad : Now.Style->COk);
    }
    SignedOut->SetVisibility(bOut ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    SignedIn->SetVisibility(bIn ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);

    if (bOut) {
      SignIn->SetEnabled(bFree);
      Closed->SetVisibility(Model.registrationOpen ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
      if (Domain.Set(Model.passkeyDomain)) {
        Bound->SetText(FText::FromString(
            TEXT("Creating an account asks for nothing. The server stores the passkey's public key, a generated name you can change, and what you play. "
                 "Passkeys of this server are bound to ") +
            (Model.passkeyDomain.empty() ? FString(TEXT("its address")) : Domain.Get().ToString()) + TEXT(" and do not work on another server.")));
      }
      OutLegal.Show(Model);
      OutFlow.Settle();
      bRenameSent = false;
    }
    if (!bIn) return;

    HeaderName.Show(Model);
    Tiers.Show(Model.tiers);
    Warning.Show(Model.warning);
    HeaderSignOut->SetEnabled(bFree);
    HeaderFlow.Settle();

    Queue->SetVisibility(Frame.queue.available ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    if (Frame.queue.available) Queue->Update(Now);

    // The field is emptied when the name changed after "Change name".
    if (NameSeen.Set(Model.name) && bRenameSent) {
      bRenameSent = false;
      NewName->SetText(FText::GetEmpty());
    }
    if (!More->IsOpen()) return;

    CardName.Show(Model);
    Rename->SetEnabled(bFree);
    NameFlow.Settle();

    WarningShort.Show(Model.warningShort);
    ShowPasskeys(Model, bFree);
    AddPasskey->SetEnabled(bFree);
    PasskeyFlow.Settle();

    ShowRecord(Model);
    RecordFlow.Settle();

    Download->SetEnabled(bFree);
    Delete->SetEnabled(bFree);
    DataSignOut->SetEnabled(bFree);
    DataLegal.Show(Model);
    DataFlow.Settle();
  }

  /** The home screen's "Matchmaking" button enters the panel at the queue's mode select. */
  virtual void TakeFocus() override { Queue->TakeFocus(); }

private:
  /** A passkey's row: its label, its dates, and "Remove" where the view allows it. */
  struct FPasskeyRow {
    TSharedPtr<STextBlock> Label;
    CyberlaneUiText::FKept LabelKept;
    bool bCurrent = false;
    CyberlaneMenu::FViewText Dates;
    TSharedPtr<SCyberlaneButton> Remove;
    std::string Id;
  };
  /** A row of two texts of the view (a rating, an ownership line). */
  struct FPairRow {
    CyberlaneMenu::FViewText Label, Value;
  };

  TSharedRef<SWidget> MakeSignedOut(FCyberlaneUiContext& InContext) {
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const TSharedRef<SWidget> Made = Card(InContext, INVTEXT("Account"), OutFlow);
    AddParagraph(InContext, OutFlow, Paragraph(InContext, Style.CInk,
      INVTEXT("You can play without an account as a guest in rooms for free play. An account keeps a rating, your ownership records and a "
              "match history, and lets you use the queue.")));
    AddParagraph(InContext, OutFlow, SNew(SCyberlanePanel).Context(&InContext).Kind(ECyberlanePanelKind::Note).Text(RecoveryNotice()));
    AddRow(InContext, OutFlow, SNew(SHorizontalBox)
      + SHorizontalBox::Slot().AutoWidth()[
        SAssignNew(SignIn, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Sign in in your browser"))
          .OnClicked_Lambda([this] { Context->Send(cl::view::AccountSignIn{}); })
      ]);
    AddParagraph(InContext, OutFlow, SAssignNew(Closed, STextBlock).Font(Style.Text(Style.TSmall)).ColorAndOpacity(Style.CInk).AutoWrapText(true)
      .Text(INVTEXT("This server does not take new accounts at the moment.")));
    AddParagraph(InContext, OutFlow, SAssignNew(Bound, STextBlock).Font(Style.Text(SmallPrintPx)).ColorAndOpacity(Style.CInk3).AutoWrapText(true));
    OutLegal.Make(InContext);
    AddParagraph(InContext, OutFlow, OutLegal.Row.ToSharedRef());
    return Made;
  }

  TSharedRef<SWidget> MakeHeader(FCyberlaneUiContext& InContext) {
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const TSharedRef<SWidget> Made = Card(InContext, INVTEXT("Account"), HeaderFlow);
    HeaderName.Make(InContext, INVTEXT("Signed in as "), INVTEXT(" (a generated name; change it below)"));
    AddParagraph(InContext, HeaderFlow, HeaderName.Row.ToSharedRef());
    Tiers.Block = Paragraph(InContext, Style.CInk);
    AddParagraph(InContext, HeaderFlow, Tiers.Block.ToSharedRef());
    Warning.Block = Paragraph(InContext, Style.CWarn);
    AddParagraph(InContext, HeaderFlow, Warning.Block.ToSharedRef());
    AddRow(InContext, HeaderFlow, SNew(SHorizontalBox)
      + SHorizontalBox::Slot().AutoWidth()[
        SAssignNew(HeaderSignOut, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Sign out"))
          .OnClicked_Lambda([this] { Context->Send(cl::view::AccountSignOut{}); })
      ]);
    return Made;
  }

  TSharedRef<SWidget> MakeNameCard(FCyberlaneUiContext& InContext) {
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const TSharedRef<SWidget> Made = Card(InContext, INVTEXT("Name"), NameFlow);
    CardName.Make(InContext, FText::GetEmpty(), INVTEXT(" (generated; you can pick your own)"));
    AddParagraph(InContext, NameFlow, CardName.Row.ToSharedRef());
    AddRow(InContext, NameFlow, SNew(SHorizontalBox)
      + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
        SNew(SBox).MinDesiredWidth(FieldMinWidth)[
          SAssignNew(NewName, SCyberlaneField).Context(&InContext).HintText(INVTEXT("3 to 16 characters")).MaxLength(NameLength)
        ]
      ]
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S2, 0.f, 0.f, 0.f)[
        SAssignNew(Rename, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Change name"))
          .OnClicked_Lambda([this] {
            Context->Send(cl::view::AccountRename{TCHAR_TO_UTF8(*NewName->GetText().ToString())});
            bRenameSent = true;
          })
      ]);
    AddParagraph(InContext, NameFlow, SmallPrint(InContext,
      INVTEXT("Letters, digits and single spaces, dots, dashes or underscores. The name is shown to other players. It is not needed to sign in.")));
    return Made;
  }

  TSharedRef<SWidget> MakePasskeyCard(FCyberlaneUiContext& InContext) {
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const TSharedRef<SWidget> Made = Card(InContext, INVTEXT("Passkeys"), PasskeyFlow);
    WarningShort.Block = Paragraph(InContext, Style.CWarn);
    AddParagraph(InContext, PasskeyFlow, WarningShort.Block.ToSharedRef());
    AddParagraph(InContext, PasskeyFlow, SNew(SCyberlanePanel).Context(&InContext).Kind(ECyberlanePanelKind::Note).Text(RecoveryNotice()));
    AddParagraph(InContext, PasskeyFlow, SAssignNew(PasskeyList, SVerticalBox));
    // The browser's note field for the new passkey is not here: the passkey is made on the account service's page.
    AddRow(InContext, PasskeyFlow, SNew(SHorizontalBox)
      + SHorizontalBox::Slot().AutoWidth()[
        SAssignNew(AddPasskey, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Add a passkey on this device"))
          .OnClicked_Lambda([this] { Context->Send(cl::view::AccountAddPasskey{}); })
      ]);
    AddParagraph(InContext, PasskeyFlow, SmallPrint(InContext,
      INVTEXT("Adding a passkey, removing one and deleting the account each ask for one of the account's passkeys first, every time; being "
              "signed in is not enough. Adding therefore shows two dialogs: an existing passkey confirms, then the new one is created. To add "
              "a passkey on another device, sign in there with a passkey that is synced to it or use a security key, then add one here. To "
              "remove a lost passkey, sign in with another one.")));
    return Made;
  }

  TSharedRef<SWidget> MakeRecordCard(FCyberlaneUiContext& InContext) {
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const TSharedRef<SWidget> Made = Card(InContext, INVTEXT("Rating"), RecordFlow);
    AddParagraph(InContext, RecordFlow, SAssignNew(NoRating, STextBlock).Font(Style.Text(Style.TSmall)).ColorAndOpacity(Style.CInk).AutoWrapText(true)
      .Text(INVTEXT("No ranked matches yet. Only the fully scripted modes are ranked; the other modes are rated for matchmaking only and show no tier.")));
    AddParagraph(InContext, RecordFlow, SAssignNew(RatingList, SVerticalBox));
    Placement.Block = SmallPrint(InContext);
    AddParagraph(InContext, RecordFlow, Placement.Block.ToSharedRef());
    AddHeading(InContext, RecordFlow, INVTEXT("Ownership"));
    AddParagraph(InContext, RecordFlow, SAssignNew(OwnershipList, SVerticalBox));
    AddHeading(InContext, RecordFlow, INVTEXT("Recent matches"));
    AddParagraph(InContext, RecordFlow, SAssignNew(NoMatches, STextBlock).Font(Style.Text(Style.TSmall)).ColorAndOpacity(Style.CInk).Text(INVTEXT("None yet.")));
    AddParagraph(InContext, RecordFlow, SAssignNew(MatchList, SVerticalBox));
    return Made;
  }

  TSharedRef<SWidget> MakeDataCard(FCyberlaneUiContext& InContext) {
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const TSharedRef<SWidget> Made = Card(InContext, INVTEXT("Your data"), DataFlow);
    AddParagraph(InContext, DataFlow, Paragraph(InContext, Style.CInk,
      INVTEXT("Everything this server stores about the account as one file, and the way to delete all of it.")));
    // Downloading and deleting open the account service's page in the system browser; the game asks nothing itself.
    AddRow(InContext, DataFlow, SNew(SHorizontalBox)
      + SHorizontalBox::Slot().AutoWidth()[
        SAssignNew(Download, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Download my data"))
          .OnClicked_Lambda([this] { Context->Send(cl::view::AccountDownloadData{}); })
      ]
      + SHorizontalBox::Slot().AutoWidth().Padding(Style.S2, 0.f, 0.f, 0.f)[
        SAssignNew(Delete, SCyberlaneButton).Context(&InContext).Variant(ECyberlaneButtonVariant::Danger).Text(INVTEXT("Delete account"))
          .OnClicked_Lambda([this] { Context->Send(cl::view::AccountDelete{}); })
      ]
      + SHorizontalBox::Slot().AutoWidth().Padding(Style.S2, 0.f, 0.f, 0.f)[
        SAssignNew(DataSignOut, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Sign out"))
          .OnClicked_Lambda([this] { Context->Send(cl::view::AccountSignOut{}); })
      ]);
    DataLegal.Make(InContext);
    AddParagraph(InContext, DataFlow, DataLegal.Row.ToSharedRef());
    return Made;
  }

  /** The passkey list: its rows are made again only when their number changes. */
  void ShowPasskeys(const cl::view::Account& Model, bool bFree) {
    const FCyberlaneUiStyle& Style = *Context->Style;
    const int32 Count = static_cast<int32>(Model.passkeys.size());
    if (Passkeys.Num() != Count) {
      PasskeyList->ClearChildren();
      Passkeys.Reset();
      Passkeys.SetNum(Count);
      for (int32 I = 0; I < Count; ++I) {
        FPasskeyRow& Row = Passkeys[I];
        Row.Dates.Block = SmallPrint(*Context);
        PasskeyList->AddSlot().AutoHeight()[ListRow(I == 0, SNew(SHorizontalBox)
          + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
            SAssignNew(Row.Label, STextBlock).Font(Style.Text(Style.TSmall)).ColorAndOpacity(Style.CInk)
          ]
          + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S3, 0.f, 0.f, 0.f)[Row.Dates.Block.ToSharedRef()]
          + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S3, 0.f, 0.f, 0.f)[
            SAssignNew(Row.Remove, SCyberlaneButton).Context(Context).Variant(ECyberlaneButtonVariant::Danger).Text(INVTEXT("Remove"))
              .OnClicked_Lambda([this, I] {
                if (Passkeys.IsValidIndex(I)) Context->Send(cl::view::AccountRemovePasskey{Passkeys[I].Id});
              })
          ])];
      }
    }
    for (int32 I = 0; I < Count; ++I) {
      const cl::view::AccountPasskey& Passkey = Model.passkeys[I];
      FPasskeyRow& Row = Passkeys[I];
      if (Row.Id != Passkey.id) Row.Id.assign(Passkey.id);
      if (Row.LabelKept.Set(Passkey.label) || Passkey.current != Row.bCurrent) {
        Row.bCurrent = Passkey.current;
        Row.Label->SetText(Passkey.current ? FText::FromString(Row.LabelKept.Get().ToString() + TEXT(" (signed in with this one)")) : Row.LabelKept.Get());
      }
      Row.Dates.Show(Passkey.dates);
      Row.Remove->SetVisibility(Passkey.removable ? EVisibility::Visible : EVisibility::Collapsed);
      Row.Remove->SetEnabled(bFree);
    }
    PasskeyList->SetVisibility(Count > 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
  }

  /** Rating, placement, ownership and the recent matches. */
  void ShowRecord(const cl::view::Account& Model) {
    const FCyberlaneUiStyle& Style = *Context->Style;
    const int32 RatingCount = static_cast<int32>(Model.rating.size());
    if (Ratings.Num() != RatingCount) {
      RatingList->ClearChildren();
      Ratings.Reset();
      Ratings.SetNum(RatingCount);
      for (int32 I = 0; I < RatingCount; ++I) {
        Ratings[I].Label.Block = CyberlaneMenu::Text(*Context, Style.TSmall, 400, Style.CInk);
        Ratings[I].Value.Block = Bold(*Context);
        RatingList->AddSlot().AutoHeight()[ListRow(I == 0, SNew(SHorizontalBox)
          + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Ratings[I].Label.Block.ToSharedRef()]
          + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S3, 0.f, 0.f, 0.f)[Ratings[I].Value.Block.ToSharedRef()])];
      }
    }
    for (int32 I = 0; I < RatingCount; ++I) {
      Ratings[I].Label.Show(Model.rating[I].label);
      Ratings[I].Value.Show(Model.rating[I].value);
    }
    NoRating->SetVisibility(RatingCount > 0 ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
    RatingList->SetVisibility(RatingCount > 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    Placement.Show(Model.placement);

    const int32 OwnedCount = static_cast<int32>(Model.ownership.size());
    if (Owned.Num() != OwnedCount) {
      OwnershipList->ClearChildren();
      Owned.Reset();
      Owned.SetNum(OwnedCount);
      for (int32 I = 0; I < OwnedCount; ++I) {
        Owned[I].Label.Block = CyberlaneMenu::Text(*Context, Style.TSmall, 400, Style.CInk);
        Owned[I].Value.Block = Paragraph(*Context, Style.CInk);
        // One paragraph per line: the label, then its value.
        OwnershipList->AddSlot().AutoHeight().Padding(0.f, I == 0 ? 0.f : Style.S1, 0.f, 0.f)[SNew(SHorizontalBox)
          + SHorizontalBox::Slot().AutoWidth()[Owned[I].Label.Block.ToSharedRef()]
          + SHorizontalBox::Slot().FillWidth(1.f)[Owned[I].Value.Block.ToSharedRef()]];
      }
    }
    for (int32 I = 0; I < OwnedCount; ++I) {
      Owned[I].Label.Show(Model.ownership[I].label);
      Owned[I].Value.Show(Model.ownership[I].value);
    }
    OwnershipList->SetVisibility(OwnedCount > 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);

    const int32 MatchCount = static_cast<int32>(Model.recentMatches.size());
    if (Matches.Num() != MatchCount) {
      MatchList->ClearChildren();
      Matches.Reset();
      Matches.SetNum(MatchCount);
      for (int32 I = 0; I < MatchCount; ++I) {
        Matches[I].Block = Paragraph(*Context, Style.CInk);
        MatchList->AddSlot().AutoHeight()[ListRow(I == 0, Matches[I].Block.ToSharedRef())];
      }
    }
    for (int32 I = 0; I < MatchCount; ++I) Matches[I].Show(Model.recentMatches[I]);
    NoMatches->SetVisibility(MatchCount > 0 ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
    MatchList->SetVisibility(MatchCount > 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
  }

  FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<SCyberlaneMenuPart> Queue;
  TSharedPtr<SBox> SignedOut;
  TSharedPtr<SVerticalBox> SignedIn, PasskeyList, RatingList, OwnershipList, MatchList;
  TSharedPtr<SCyberlaneFold> More;
  TSharedPtr<STextBlock> MoreSign, Closed, Bound, NoRating, NoMatches;
  TSharedPtr<SCyberlaneButton> SignIn, HeaderSignOut, Rename, AddPasskey, Download, Delete, DataSignOut;
  TSharedPtr<SCyberlaneField> NewName;
  CyberlaneMenu::FFlow OutFlow, HeaderFlow, NameFlow, PasskeyFlow, RecordFlow, DataFlow;
  FNameLine HeaderName, CardName;
  FLegal OutLegal, DataLegal;
  CyberlaneMenu::FViewText Message, Tiers, Warning, WarningShort, Placement;
  CyberlaneUiText::FKept Domain, NameSeen;
  TArray<FPasskeyRow> Passkeys;
  TArray<FPairRow> Ratings, Owned;
  TArray<CyberlaneMenu::FViewText> Matches;
  bool bMessageBad = false;
  /** "Change name" was pressed and the view has not shown another name since. */
  bool bRenameSent = false;
};

}  // namespace AccountPanel

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeAccountPanel(FCyberlaneUiContext& Context) {
  return SNew(AccountPanel::SAccountPanel, Context);
}
