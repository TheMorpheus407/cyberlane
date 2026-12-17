// The Program editor's edit view: toolbar with the install button, the notice, the error banner, the header (name,
// kind, undo and redo, proc), and the tree of cards it hosts. It owns the editor's keys and the one add menu.
// Design: docs/unreal/modules/ui/shop.md, section EditorForm.cpp.
// Browser reference: packages/client/src/shop/editor.ts (render, header, showErrors, showNotice, onKey), advancedEditor.ts
// (edit, the install button), shop/editor.css.
#include "Common/SButton.h"
#include "Common/SScroll.h"
#include "Common/SSelect.h"
#include "Common/STooltip.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "ShopViews.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace EditorForm {
namespace {
constexpr double NoticeSeconds = 7.;
constexpr int32 NameLimit = 24;
constexpr float HeaderControlHeight = 30.f;

// A Program's name as it is kept: no control characters, at most 24.
FString SanitiseName(const FString& Typed) {
  FString Clean;
  Clean.Reserve(Typed.Len());
  for (const TCHAR Char : Typed) {
    if (Char > TEXT('\x1F')) Clean.AppendChar(Char);
  }
  return Clean.Left(NameLimit);
}

class SView final : public SShopView {
public:
  SLATE_BEGIN_ARGS(SView) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    Env = InEnv;
    Host.Env = InEnv;
    Host.CardAt = [this](cl::view::Text Path) { return CardAt(Path); };
    Host.Reveal = [this](const TSharedRef<SWidget>& Widget) { ToReveal.Add(Widget); };
    const FCyberlaneUiStyle& Style = Env->Style();
    const FCyberlaneUiContext* Ui = Env->Ui;
    const FShopPalette& P = FShopPalette::Get();
    constexpr float BodyPx = 13.f, HintPx = 11.5f, ErrorPx = 11.f;

    // The install button: gold on the gold well while it can be pressed, the default disabled look else.
    FShopButtonLook InstallLook = EditorParts::ButtonLook(*Ui, HeaderControlHeight, 12.f);
    InstallLook.Normal = {Style.TerminalGoldWell.Stops[0].Colour, Style.CGold, Style.CGold};
    InstallLook.Hovered = InstallLook.Normal;
    InstallLook.Selected = InstallLook.Normal;
    InstallLook.NormalGradient = &Style.TerminalGoldWell;
    FShopBoxLook ErrorLook;
    ErrorLook.Fill = Style.CBadWash;
    ErrorLook.LeftLine = Style.CBad;
    ErrorLook.LeftLineWidth = 2.f;
    ErrorLook.Round(2.f);
    FShopBoxLook NoticeLook;
    NoticeLook.Fill = Style.CRaised;
    NoticeLook.Border = Style.CAccent;
    FShopBoxLook BannerLook;
    BannerLook.Fill = P.ErrorBannerFill;
    BannerLook.Border = Style.CBad;
    HeaderLook.Fill = Style.CBg;
    HeaderLook.Border = Style.CLine;
    ProcMark.Fill = P.ErrorMarkFill;
    ProcMark.Border = Style.CBad;

    const auto SmallLabel = [&Style](const TCHAR* Words) {
      return SNew(STextBlock).Text(FText::FromString(Words)).Font(EditorParts::SmallLabelFont(Style)).ColorAndOpacity(Style.CInk3).TransformPolicy(ETextTransformPolicy::ToUpper);
    };
    // The label is wider than its 150 px column at this tracking: it wraps onto a second line, as in the browser.
    const TSharedRef<STextBlock> ProcLabel = SmallLabel(TEXT("On-hit strength (proc)"));
    ProcLabel->SetAutoWrapText(true);
    ProcLabelWidget = ProcLabel;

    ChildSlot[SNew(SShopBox).Look(EditorViews::AreaLook()).Padding(FMargin(12.f, 8.f))[
        SNew(SVerticalBox) +
        // Toolbar: back on the left, install (and its refusal) on the right.
        SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[
            SNew(SHorizontalBox) +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
                SAssignNew(Back, SCyberlaneButton).Context(Ui).Text(FText::FromString(TEXT("‹ Programs"))).OnClicked_Lambda([this] {
                  Env->Send(cl::view::EditorBack{});
                })] +
            SHorizontalBox::Slot().FillWidth(1.f) +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
                SAssignNew(Install, SShopButton).Context(Ui).Look(InstallLook).OnClicked_Lambda([this] { Env->Send(cl::view::EditorInstall{}); })] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)[
                SAssignNew(InstallErrorBox, SShopBox).Look(ErrorLook).Padding(FMargin(8.f, 3.f)).Visibility(EVisibility::Collapsed)[
                    SAssignNew(InstallError, SShopLabel).Font(Style.Text(ErrorPx, 650)).ColorAndOpacity(Style.CBad)]]] +
        // The notice stays at the top of the scroll area, above the cards.
        SVerticalBox::Slot().AutoHeight().Padding(12.f, 0.f, 12.f, 8.f)[
            SAssignNew(NoticeBox, SBox).Visibility(EVisibility::Collapsed)[
                SAssignNew(NoticeButton, SShopButton).Context(Ui).Look(NoticeButtonLook(*Ui)).IsFocusable(false).OnClicked_Lambda([this] {
                  Env->Send(cl::view::EditorDismissNotice{});
                  DismissedAt = ShownNoticeAt;
                })]] +
        SVerticalBox::Slot().FillHeight(1.f)[
            SAssignNew(Scroll, SCyberlaneScroll).Context(Ui).IsContained(true)[
                SNew(SBox).Padding(FMargin(12.f, 10.f, 12.f, 40.f))[
                    SNew(SVerticalBox) +
                    // The error banner.
                    SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[
                        SAssignNew(Banner, SShopBox).Look(BannerLook).Padding(FMargin(10.f, 7.f)).Visibility(EVisibility::Collapsed)[
                            SNew(SVerticalBox) +
                            SVerticalBox::Slot().AutoHeight()[
                                SNew(STextBlock).Text(FText::FromString(TEXT("This Program cannot be bought yet"))).Font(Style.Text(BodyPx, 700)).ColorAndOpacity(P.ErrorBannerHead)] +
                            SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[
                                SAssignNew(ProblemsLine, SHorizontalBox) +
                                SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Problems, SShopLabel).Font(Style.Text(BodyPx)).ColorAndOpacity(Style.CInk)] +
                                SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
                                    SAssignNew(ShowLink, SShopButton).Context(Ui).Look(EditorParts::LinkLook(*Ui)).Text(FText::FromString(TEXT("Show"))).OnClicked_Lambda([this] {
                                      ShowFirstProblem();
                                    })]] +
                            SVerticalBox::Slot().AutoHeight()[SAssignNew(LooseErrors, SEditorBullets).Host(&Host).IsBoxed(false)]]] +
                    // The header.
                    SVerticalBox::Slot().AutoHeight()[
                        SAssignNew(Header, SShopBox).Look(HeaderLook).Padding(FMargin(12.f, 10.f))[
                            SNew(SVerticalBox) +
                            SVerticalBox::Slot().AutoHeight()[
                                SNew(SHorizontalBox) +
                                SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 10.f, 0.f)[
                                    SNew(SBox).MinDesiredWidth(200.f)[
                                        SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)[SmallLabel(TEXT("Name"))] +
                                        SVerticalBox::Slot().AutoHeight()[
                                            SAssignNew(Name, SEditorField)
                                                .Host(&Host)
                                                .Font(Style.Text(15.f, 700))
                                                .MinHeight(HeaderControlHeight)
                                                .Padding(FMargin(8.f, 0.f))
                                                .HintText(FText::FromString(TEXT("Name your Program")))
                                                .Sanitise(&SanitiseName)
                                                .OnChanged_Lambda([this](const FString& Text) { Env->Send(cl::view::EditorName{std::string(TCHAR_TO_UTF8(*Text))}); })]]] +
                                SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)[
                                    SNew(SBox).WidthOverride(150.f)[
                                        SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)[SmallLabel(TEXT("Kind"))] +
                                        SVerticalBox::Slot().AutoHeight()[
                                            SAssignNew(Kind, SCyberlaneSelect).Context(Ui).OnSelectionChanged_Lambda([this](int32 Index) {
                                              if (KindValues.IsValidIndex(Index) && !KindValues[Index].empty()) Env->Send(cl::view::EditorKind{KindValues[Index]});
                                            })]]] +
                                SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[
                                    SAssignNew(History, SHorizontalBox) +
                                    SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[
                                        SAssignNew(UndoButton, SShopButton)
                                            .Context(Ui)
                                            .Look(EditorParts::ButtonLook(*Ui, HeaderControlHeight, 9.f))
                                            .Text(FText::FromString(TEXT("↶ Undo")))
                                            .OnClicked_Lambda([this] { Env->Send(cl::view::EditorUndo{}); })] +
                                    SHorizontalBox::Slot().AutoWidth()[
                                        SAssignNew(RedoButton, SShopButton)
                                            .Context(Ui)
                                            .Look(EditorParts::ButtonLook(*Ui, HeaderControlHeight, 9.f))
                                            .Text(FText::FromString(TEXT("Redo ↷")))
                                            .OnClicked_Lambda([this] { Env->Send(cl::view::EditorRedo{}); })]]] +
                            // The proc row: label and number control; dim (and still usable) while it is not in effect.
                            SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[
                                SAssignNew(ProcRow, SShopBox)[
                                    SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[SNew(SBox).WidthOverride(150.f)[ProcLabel]] +
                                    SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
                                        SAssignNew(Proc, SEditorNumber).Host(&Host).HasUnit(false).OnChanged_Lambda([this](bool, float Value) {
                                          Env->Send(cl::view::EditorProc{Value});
                                        })]]] +
                            SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[
                                SAssignNew(ProcHint, SShopLabel).Font(Style.Text(HintPx)).ColorAndOpacity(Style.CInk2).AutoWrapText(true)] +
                            SVerticalBox::Slot().AutoHeight()[SAssignNew(HeaderErrors, SEditorBullets).Host(&Host)]]] +
                    // The tree: the root card; every other card hangs in a slot of its parent.
                    SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f + 6.f, 0.f, 0.f)[SAssignNew(Tree, SBox)]]]]]];
    CyberlaneTooltip::SetText(*NoticeButton, FText::FromString(TEXT("Click to close")));
    CyberlaneTooltip::SetText(*ShowLink, FText::FromString(TEXT("Scroll to the first problem")));
    CyberlaneTooltip::SetText(*UndoButton, FText::FromString(TEXT("Undo the last change (Z while the editor has the focus)")));
    CyberlaneTooltip::SetText(*RedoButton, FText::FromString(TEXT("Redo what was undone (Y while the editor has the focus)")));
    CyberlaneTooltip::SetText(
        *Kind, FText::FromString(TEXT("Active: you cast it. Passive: always on or fired by a trigger. Channel: you stand still while it runs. Toggle: on until you switch it off.")));
  }

  virtual void Update(const cl::view::Frame& Frame) override {
    const cl::view::EditorDraft& Draft = Frame.editor.draft;
    Host.Now = Frame.now;
    Host.bReadOnly = Draft.readOnly;

    // What the last update asked for once its layout exists: the focus the draft named, the cards to bring into view.
    if (const TSharedPtr<SWidget> Target = FocusAfterLayout.Pin()) FSlateApplication::Get().SetKeyboardFocus(Target, EFocusCause::SetDirectly);
    FocusAfterLayout.Reset();
    if (bFocusPending) {
      bFocusPending = false;
      ApplyFocus();
    }
    for (const TWeakPtr<SWidget>& Weak : ToReveal) {
      if (const TSharedPtr<SWidget> Widget = Weak.Pin()) Scroll->ScrollIntoView(Widget.ToSharedRef());
    }
    ToReveal.Reset();

    // A purchase on its way closes the menu; so does the loss of the card it belonged to.
    if (Host.IsMenuOpen()) {
      bool bCardThere = false;
      for (const cl::view::EditorCard& Card : Draft.cards) bCardThere |= Card.path == Host.MenuPath;
      if (Draft.readOnly || !bCardThere) Host.CloseMenu(false);
    }

    // Toolbar.
    Install->Show(Draft.install);
    Install->SetEnabled(Draft.installable);
    InstallError->Show(Draft.installError);
    InstallErrorBox->SetVisibility(Draft.installError.empty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);

    // The notice: until it is clicked away, or 7 s after its time on the display clock; a new one starts again.
    ShownNoticeAt = Draft.noticeAt;
    const bool bNotice = !Draft.notice.empty() && Draft.noticeAt != DismissedAt && Frame.now - Draft.noticeAt < NoticeSeconds;
    NoticeBox->SetVisibility(bNotice ? EVisibility::Visible : EVisibility::Collapsed);
    if (bNotice) NoticeButton->Show(Draft.notice);

    // Banner.
    const bool bBanner = !Draft.problems.empty() || !Draft.looseErrors.empty();
    Banner->SetVisibility(bBanner ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    ProblemsLine->SetVisibility(Draft.problems.empty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
    Problems->Show(Draft.problems);
    LooseErrors->Set(Draft.looseErrors);

    // Header.
    if (bHeaderReadOnly != Draft.readOnly || !bHeaderStyled) {
      bHeaderStyled = true;
      bHeaderReadOnly = Draft.readOnly;
      FShopBoxLook Look = HeaderLook;
      if (Draft.readOnly) Look.Fill = FLinearColor::Transparent;
      Header->SetLook(Look);
      History->SetVisibility(Draft.readOnly ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
    }
    Name->SetText(CyberlaneUiText::String(Draft.name));
    Name->SetEnabled(!Draft.readOnly);
    Name->SetHasErrorMark(!Draft.nameError.empty());
    UpdateKinds(Draft);
    UndoButton->SetEnabled(Draft.canUndo);
    RedoButton->SetEnabled(Draft.canRedo);
    FEditorNumberModel ProcModel;
    ProcModel.Value = Draft.proc;
    ProcModel.Min = 0.f;
    ProcModel.Max = 1.f;
    ProcModel.Step = 0.05f;
    Proc->Set(ProcModel, !Draft.readOnly);
    Proc->Flush();
    constexpr float InertOpacity = 0.55f;
    ProcRow->SetRenderOpacity(Draft.procInert ? InertOpacity : 1.f);
    if (const bool bMark = !Draft.procError.empty(); bMark != bProcMarked) {
      bProcMarked = bMark;
      ProcRow->SetLook(bMark ? ProcMark : FShopBoxLook());
    }
    ProcHint->Show(Draft.procHint);
    if (ProcTip.Set(Draft.procHint)) CyberlaneTooltip::SetText(*ProcLabelWidget, ProcTip.Get());
    HeaderErrors->Set(Draft.headerErrors);

    // The cards: every card of the draft is shown again; those no longer in it are dropped.
    Seen.Reset();
    for (const cl::view::EditorCard& Card : Draft.cards) {
      const TSharedRef<SEditorCard> Widget = CardAt(Card.path);
      Widget->Update(Card, Draft);
      Seen.Add(&Widget.Get());
    }
    for (auto It = Cards.CreateIterator(); It; ++It) {
      if (!Seen.Contains(It.Value().Get())) It.RemoveCurrent();
    }
    const TSharedPtr<SEditorCard> Root = Draft.cards.empty() ? nullptr : Cards.FindRef(CyberlaneUiText::String(Draft.cards[0].path));
    if (Root != ShownRoot) {
      ShownRoot = Root;
      Tree->SetContent(Root ? StaticCastSharedRef<SWidget>(Root.ToSharedRef()) : SNullWidget::NullWidget);
    }

    // The control the draft names takes the focus after a change, once the rebuilt cards are laid out.
    if (!Draft.focusPath.empty() && (FocusPath != Draft.focusPath || FocusField != Draft.focusField || FocusFlashAt != Draft.flashAt)) bFocusPending = true;
    FocusPath.assign(Draft.focusPath);
    FocusField.assign(Draft.focusField);
    FocusFlashAt = Draft.flashAt;
    // After an undo or redo the focus stays in the form: on the form itself when the control that had it is gone.
    if (bFocusInside && !bFocusPending && !FSlateApplication::Get().GetKeyboardFocusedWidget()) FocusAfterLayout = AsShared();
  }

  virtual void TakeFocus() override { Back->TakeFocus(); }

  virtual bool CloseOnEscape() override {
    if (!Host.IsMenuOpen()) return false;
    Host.CloseMenu(true);
    return true;
  }

  virtual void Leave() override { Host.CloseMenu(false); }

  virtual bool SupportsKeyboardFocus() const override { return true; }

private:
  static FShopButtonLook NoticeButtonLook(const FCyberlaneUiContext& Ui) {
    const FCyberlaneUiStyle& S = *Ui.Style;
    constexpr float BodyPx = 13.f;
    FShopButtonLook Look;
    Look.Normal = {S.CRaised, S.CAccent, S.CInk};
    Look.Hovered = Look.Normal;
    Look.Disabled = Look.Normal;
    Look.Selected = Look.Normal;
    Look.Padding = FMargin(10.f, 6.f);
    Look.Font = S.Text(BodyPx);
    Look.Align = HAlign_Left;
    return Look;
  }

  TSharedRef<SEditorCard> CardAt(cl::view::Text Path) {
    TSharedPtr<SEditorCard>& Card = Cards.FindOrAdd(CyberlaneUiText::String(Path));
    if (!Card) SAssignNew(Card, SEditorCard).Host(&Host);
    return Card.ToSharedRef();
  }

  void UpdateKinds(const cl::view::EditorDraft& Draft) {
    uint32 Shape = static_cast<uint32>(Draft.kinds.size());
    int32 Selected = INDEX_NONE;
    for (int32 Index = 0; Index < static_cast<int32>(Draft.kinds.size()); ++Index) {
      Shape = HashCombineFast(Shape, FCrc::MemCrc32(Draft.kinds[Index].label.data(), static_cast<int32>(Draft.kinds[Index].label.size())));
      if (Draft.kinds[Index].selected) Selected = Index;
    }
    // Without a kind the select shows `Choose a kind` as a first entry that chooses nothing.
    const bool bPlaceholder = Selected == INDEX_NONE;
    Shape = HashCombineFast(Shape, bPlaceholder ? 1u : 0u);
    if (!bKindsBuilt || Shape != KindsShape) {
      bKindsBuilt = true;
      KindsShape = Shape;
      TArray<FText> Labels;
      KindValues.Reset();
      if (bPlaceholder) {
        Labels.Add(FText::FromString(TEXT("Choose a kind")));
        KindValues.Emplace();
      }
      for (const cl::view::ParamOption& Option : Draft.kinds) {
        Labels.Add(CyberlaneUiText::Text(Option.label));
        KindValues.Emplace(Option.value);
      }
      Kind->SetOptions(Labels);
    }
    Kind->SetSelectedIndex(bPlaceholder ? 0 : Selected);
    Kind->SetEnabled(!Draft.readOnly);
  }

  void ApplyFocus() {
    const cl::view::Text Path = FocusPath, Field = FocusField;
    if (Path == "header") {
      if (Field == "kind") Kind->TakeFocus();
      if (Field == "name") Name->TakeFocus();
      return;
    }
    if (const TSharedPtr<SEditorCard> Card = Cards.FindRef(CyberlaneUiText::String(Path)); Card && Card->Focus(Field)) return;
    FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::SetDirectly);
  }

  // The banner's `Show`: the first card with errors comes into view and flashes gold.
  void ShowFirstProblem() {
    for (const TPair<FString, TSharedPtr<SEditorCard>>& Entry : CardsInOrder()) {
      if (!Entry.Value->HasErrors()) continue;
      ToReveal.Add(Entry.Value);
      Entry.Value->FlashNow();
      return;
    }
    // Only the header has errors.
    ToReveal.Add(Header);
  }

  // The cards in display order: the order the draft lists them in is the order they were last updated in.
  TArray<TPair<FString, TSharedPtr<SEditorCard>>> CardsInOrder() const {
    TArray<TPair<FString, TSharedPtr<SEditorCard>>> Ordered = Cards.Array();
    Ordered.Sort([](const TPair<FString, TSharedPtr<SEditorCard>>& A, const TPair<FString, TSharedPtr<SEditorCard>>& B) {
      return A.Value->GetCachedGeometry().GetAbsolutePosition().Y < B.Value->GetCachedGeometry().GetAbsolutePosition().Y;
    });
    return Ordered;
  }

  virtual FReply OnKeyChar(const FGeometry&, const FCharacterEvent& Event) override {
    // Z undoes and Y redoes, by the letter on the player's layout, once per press. A text field keeps its letters
    // (they never come up to the form).
    if (Event.IsRepeat() || Event.IsControlDown() || Event.IsAltDown() || Event.IsCommandDown()) return FReply::Unhandled();
    const TCHAR Char = FChar::ToLower(Event.GetCharacter());
    if (Char == TEXT('z')) {
      Host.Undo();
      return FReply::Handled();
    }
    if (Char == TEXT('y')) {
      Host.Redo();
      return FReply::Handled();
    }
    return FReply::Unhandled();
  }

  virtual FReply OnPreviewMouseButtonDown(const FGeometry&, const FPointerEvent& Event) override {
    // A press anywhere outside the add control (button and menu) closes the menu; the focus is not moved.
    if (const TSharedPtr<SWidget> Control = Host.MenuControl.Pin(); Host.IsMenuOpen() && Control) {
      if (!Control->GetCachedGeometry().IsUnderLocation(Event.GetScreenSpacePosition())) Host.CloseMenu(false);
    }
    return FReply::Unhandled();
  }

  virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event) override {
    // A press on a free spot gives the form itself the focus, so that the undo keys reach it.
    if (Event.GetEffectingButton() == EKeys::LeftMouseButton) FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::Mouse);
    return FReply::Handled();
  }

  virtual void OnFocusChanging(const FWeakWidgetPath&, const FWidgetPath& NewWidgetPath, const FFocusEvent&) override {
    bFocusInside = NewWidgetPath.IsValid() && NewWidgetPath.ContainsWidget(this);
  }

  virtual const FSlateBrush* GetFocusBrush() const override { return nullptr; }

  FShopEnv* Env = nullptr;
  FEditorHost Host;
  FShopBoxLook HeaderLook, ProcMark;
  TSharedPtr<SCyberlaneButton> Back;
  TSharedPtr<SShopButton> Install, NoticeButton, ShowLink, UndoButton, RedoButton;
  TSharedPtr<SShopBox> InstallErrorBox, Banner, Header, ProcRow;
  TSharedPtr<SShopLabel> InstallError, Problems, ProcHint;
  TSharedPtr<SBox> NoticeBox, Tree;
  TSharedPtr<SHorizontalBox> ProblemsLine, History;
  TSharedPtr<SCyberlaneScroll> Scroll;
  TSharedPtr<SEditorBullets> LooseErrors, HeaderErrors;
  TSharedPtr<SEditorField> Name;
  TSharedPtr<SCyberlaneSelect> Kind;
  TSharedPtr<SEditorNumber> Proc;
  TSharedPtr<SWidget> ProcLabelWidget;
  CyberlaneUiText::FKept ProcTip;
  TArray<std::string> KindValues;
  uint32 KindsShape = 0;
  bool bKindsBuilt = false;
  bool bHeaderStyled = false;
  bool bHeaderReadOnly = false;
  bool bProcMarked = false;
  // The notice's time as shown, and the one the player clicked away.
  double ShownNoticeAt = 0.;
  double DismissedAt = -1.;
  TMap<FString, TSharedPtr<SEditorCard>> Cards;
  TSet<const SEditorCard*> Seen;
  TSharedPtr<SEditorCard> ShownRoot;
  TArray<TWeakPtr<SWidget>> ToReveal;
  // The focus the draft last named, and whether it is still to be given.
  std::string FocusPath, FocusField;
  double FocusFlashAt = 0.;
  bool bFocusPending = false;
  bool bFocusInside = false;
  TWeakPtr<SWidget> FocusAfterLayout;
};
}  // namespace
}  // namespace EditorForm

TSharedRef<SShopView> ShopViews::MakeEditorForm(FShopEnv& Env) {
  return SNew(EditorForm::SView, &Env);
}
