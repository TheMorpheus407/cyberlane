// The package editor of the Scripts tile: title and Close, the four fields, the files as tabs with the module
// controls, the code with its line numbers and the error's line, the status line and the actions. Everything it
// shows is the view's (Frame::scripts.editor); what is typed goes to the client as it is typed, and the client's
// fields and text are taken again only when the editor's serial changes (a draft opened, another file, an error).
// Browser reference: packages/client/src/scripts/lobbyPanel.ts buildEditor, scripts/scripts.css:63-82.
#include "Common/SButton.h"
#include "Common/SControl.h"
#include "Common/SField.h"
#include "Common/SSelect.h"
#include "Common/STooltip.h"
#include "Common/UiBrushes.h"
#include "Common/UiText.h"
#include "Framework/Application/SlateApplication.h"
#include "MenuPieces.h"
#include "ScriptParts.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/SMultiLineEditableText.h"
#include "Widgets/Text/STextBlock.h"

namespace ScriptEditor {

using namespace CyberlaneMenu;

// scripts.css, px.
constexpr float AreaHeight = 280.f;
constexpr float GutterWidth = 44.f;
constexpr float CodePx = 13.f;
constexpr float CodeLine = 18.f;
constexpr float CodePadY = 6.f;
constexpr float TabPx = 11.f;
constexpr float TabHeight = 26.f;
constexpr float TabLine = 2.f;
constexpr float ModuleFieldWidth = 150.f;
constexpr float BarWidth = 6.f;

const FLinearColor& ErrorLineFill() {
  static const FLinearColor Colour = FCyberlaneUiStyle::Hex(TEXT("#7a1f2b"));
  return Colour;
}

FText Words(const TCHAR* Text) {
  return FText::FromString(Text);
}

std::string Utf8(const FText& Text) {
  const FTCHARToUTF8 Bytes(*Text.ToString());
  return std::string(Bytes.Get(), static_cast<size_t>(Bytes.Length()));
}

const FTextBlockStyle& CodeStyle() {
  static const FTextBlockStyle Style = FTextBlockStyle(FCoreStyle::Get().GetWidgetStyle<FTextBlockStyle>("NormalText"))
                                           .SetFont(FCyberlaneUiStyle::Get().Mono(CodePx))
                                           .SetColorAndOpacity(FCyberlaneUiStyle::Get().CInk);
  return Style;
}

const FScrollBarStyle& BarStyle() {
  static const FScrollBarStyle Style = [] {
    FScrollBarStyle Made;
    const FSlateNoResource None;
    const FSlateColorBrush Thumb(FCyberlaneUiStyle::Get().CLineStrong);
    Made.SetVerticalBackgroundImage(None).SetVerticalTopSlotImage(None).SetVerticalBottomSlotImage(None);
    Made.SetHorizontalBackgroundImage(None).SetHorizontalTopSlotImage(None).SetHorizontalBottomSlotImage(None);
    Made.SetNormalThumbImage(Thumb).SetHoveredThumbImage(Thumb).SetDraggedThumbImage(Thumb);
    return Made;
  }();
  return Style;
}

/** A file of the package as a tab (`.script-tab`): mono, underlined in the accent when open, in red with an error. */
class SFileTab final : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SFileTab) : _Context(nullptr) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(FText, Text)
  SLATE_ARGUMENT(bool, IsCurrent)
  SLATE_ARGUMENT(bool, IsError)
  SLATE_EVENT(FSimpleDelegate, OnClicked)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    bCurrent = InArgs._IsCurrent;
    bError = InArgs._IsError;
    OnClicked = InArgs._OnClicked;
    ConstructControl(InArgs._Context, true);
    const FCyberlaneUiStyle& Tokens = Style();
    ChildSlot[SNew(SBox).MinDesiredHeight(TabHeight).Padding(FMargin(Tokens.S2, 0.f)).VAlign(VAlign_Center)[
        SNew(STextBlock).Font(Tokens.Mono(TabPx)).ColorAndOpacity(FSlateColor::UseForeground()).Text(InArgs._Text)]];
  }

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override {
    const FCyberlaneUiStyle& S = Style();
    const FLinearColor None = FLinearColor::Transparent;
    const FLinearColor Fill = State.bHovered ? S.CRaised : None;
    if (bError) return {Fill, S.CBad, S.CBad};
    if (bCurrent) return {Fill, S.CAccent, S.CInk};
    return {Fill, None, State.bHovered ? S.CInk : S.CInk2};
  }
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState&) const override {
    CyberlaneUiBrushes::Fill(Paint, Tone.Fill);
    return CyberlaneUiBrushes::Outline({Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity}, TabLine, Tone.Line, CyberlaneUiBrushes::ESides::Bottom);
  }
  virtual void OnActivated() override { OnClicked.ExecuteIfBound(); }

  bool bCurrent = false, bError = false;
  FSimpleDelegate OnClicked;
};

/** The line numbers beside the code, scrolled with it; the error's line in red. */
class SGutter final : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SGutter) {}
  SLATE_END_ARGS()
  void Construct(const FArguments&) {}

  void Show(int32 InLines, int32 InErrorLine) {
    if (Lines == InLines && ErrorLine == InErrorLine) return;
    Lines = FMath::Max(1, InLines);
    ErrorLine = InErrorLine;
    Invalidate(EInvalidateWidgetReason::Paint);
  }
  /** The code's vertical scroll in Slate units. */
  void SetScroll(float InScroll) {
    if (FMath::IsNearlyEqual(Scroll, InScroll, 0.25f)) return;
    Scroll = InScroll;
    Invalidate(EInvalidateWidgetReason::Paint);
  }

private:
  virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(GutterWidth, CodeLine); }
  virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer,
                        const FWidgetStyle& WidgetStyle, bool) const override {
    const FCyberlaneUiStyle& S = FCyberlaneUiStyle::Get();
    const CyberlaneUiBrushes::FPaint Paint{Out, Layer, Geometry, WidgetStyle.GetColorAndOpacityTint().A};
    CyberlaneUiBrushes::Fill(Paint, S.CBg);
    CyberlaneUiBrushes::Outline(Paint, 1.f, S.CLine, CyberlaneUiBrushes::ESides::Right);
    const FSlateFontInfo Font = S.Mono(CodePx);
    const FSlateFontInfo Bold = S.Mono(CodePx, 700);
    const float Height = static_cast<float>(Geometry.GetLocalSize().Y);
    const int32 First = FMath::Max(1, FMath::FloorToInt32((Scroll - CodePadY) / CodeLine) + 1);
    const FSlateClippingZone Clip(Geometry);
    Out.PushClip(Clip);
    for (int32 Line = First; Line <= Lines; ++Line) {
      const float Top = CodePadY + (Line - 1) * CodeLine - Scroll;
      if (Top > Height) break;
      const bool bError = Line == ErrorLine;
      if (bError) CyberlaneUiBrushes::FillRect({Out, Layer + 1, Geometry, Paint.Opacity}, FVector2D(0.f, Top), FVector2D(GutterWidth - 1.f, CodeLine), ErrorLineFill());
      const FText Number = FText::AsNumber(Line, &FNumberFormattingOptions::DefaultNoGrouping());
      const FVector2D Size = CyberlaneUiBrushes::TextSize(Number, bError ? Bold : Font);
      CyberlaneUiBrushes::Text({Out, Layer + 2, Geometry, Paint.Opacity}, FVector2D(GutterWidth - 1.f - S.S2 - Size.X, Top + (CodeLine - Size.Y) * 0.5f), Number,
                               bError ? Bold : Font, bError ? FLinearColor::White : S.CInk3);
    }
    Out.PopClip();
    return Layer + 2;
  }

  int32 Lines = 1, ErrorLine = 0;
  float Scroll = 0.f;
};

/**
 * The code: the engine's multi-line text in the mono face, never wrapped, scrolling both ways, with the gutter
 * beside it. Tab indents by two spaces. While it has the keyboard focus no key reaches the game (as a field).
 */
class SCodeArea final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCodeArea) {}
  SLATE_EVENT(FOnCyberlaneFieldChanged, OnTextChanged)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    OnTextChanged = InArgs._OnTextChanged;
    const FCyberlaneUiStyle& S = FCyberlaneUiStyle::Get();
    SAssignNew(VBar, SScrollBar).Orientation(Orient_Vertical).Style(&BarStyle()).Thickness(FVector2D(BarWidth, BarWidth)).Padding(0.f);
    SAssignNew(HBar, SScrollBar).Orientation(Orient_Horizontal).Style(&BarStyle()).Thickness(FVector2D(BarWidth, BarWidth)).Padding(0.f);
    ChildSlot[SNew(SCyberlaneMenuBox)
                  .Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
                    CyberlaneUiBrushes::Fill(Paint, FCyberlaneUiStyle::Get().CVoid);
                    return CyberlaneUiBrushes::Outline({Paint.Out, Paint.Layer + 3, Paint.Geometry, Paint.Opacity}, 1.f, FCyberlaneUiStyle::Get().CLine);
                  })
                  .Padding(FMargin(1.f))
                  .ClipContent(true)[SNew(SBox).HeightOverride(AreaHeight - 2.f)[
                      SNew(SHorizontalBox) +
                      SHorizontalBox::Slot().AutoWidth()[SAssignNew(Gutter, SGutter)] +
                      SHorizontalBox::Slot().FillWidth(1.f)[
                          SNew(SOverlay) +
                          SOverlay::Slot()[SAssignNew(Text, SMultiLineEditableText)
                                               .TextStyle(&CodeStyle())
                                               .AutoWrapText(false)
                                               .Margin(FMargin(S.S2, CodePadY, S.S2, CodePadY))
                                               .LineHeightPercentage(CyberlaneUiText::LineHeight(CodeLine / CodePx, true))
                                               .AllowContextMenu(false)
                                               .VScrollBar(VBar)
                                               .HScrollBar(HBar)
                                               .IsReadOnly_Lambda([this] { return bReadOnly; })
                                               .OnKeyDownHandler(this, &SCodeArea::HandleKey)
                                               .OnTextChanged(this, &SCodeArea::HandleChanged)] +
                          SOverlay::Slot().HAlign(HAlign_Right)[VBar.ToSharedRef()] +
                          SOverlay::Slot().VAlign(VAlign_Bottom)[HBar.ToSharedRef()]]]]];
  }

  void SetReadOnly(bool bIn) { bReadOnly = bIn; }

  /** The client's text of the open file, taken when the editor's serial changed. */
  void Take(const FText& InText) {
    TGuardValue<bool> Guard(bSetting, true);
    Text->SetText(InText);
    Text->GoTo(ETextLocation::BeginningOfDocument);
    Text->ScrollTo(ETextLocation::BeginningOfDocument);
  }

  /** A Check found an error here: the cursor goes to the line and selects it. */
  void GoToLine(int32 Line) {
    const int32 Index = Line - 1;
    const FString All = Text->GetText().ToString();
    TArray<FString> Lines;
    All.ParseIntoArrayLines(Lines, false);
    const int32 Length = Lines.IsValidIndex(Index) ? Lines[Index].Len() : 0;
    Text->GoTo(FTextLocation(Index, 0));
    Text->SelectText(FTextLocation(Index, 0), FTextLocation(Index, Length));
    Text->ScrollTo(FTextLocation(FMath::Max(0, Index - 3), 0));
    if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetKeyboardFocus(Text, EFocusCause::SetDirectly);
  }

  void ShowLines(int32 Lines, int32 ErrorLine, const FText& ErrorTip) {
    Gutter->Show(Lines, ErrorLine);
    CyberlaneTooltip::SetText(*Gutter, ErrorTip);
  }

  virtual void Tick(const FGeometry& Geometry, const double Time, const float Delta) override {
    SCompoundWidget::Tick(Geometry, Time, Delta);
    // The text's scroll as its bar shows it: the share of the whole that lies above the view.
    const float Thumb = VBar->ThumbSizeFraction();
    const float View = static_cast<float>(Geometry.GetLocalSize().Y);
    Gutter->SetScroll(Thumb > 0.f && Thumb < 1.f ? VBar->DistanceFromTop() * View / Thumb : 0.f);
  }

private:
  FReply HandleKey(const FGeometry&, const FKeyEvent& Event) {
    if (Event.GetKey() == EKeys::Escape) {
      FSlateApplication::Get().SetAllUserFocusToGameViewport(EFocusCause::Cleared);
      return FReply::Handled();
    }
    // Tab indents; it does not leave the editor.
    if (Event.GetKey() == EKeys::Tab && !Event.IsControlDown() && !Event.IsAltDown() && !Event.IsCommandDown()) {
      if (!bReadOnly) Text->InsertTextAtCursor(FString(TEXT("  ")));
      return FReply::Handled();
    }
    return FReply::Unhandled();
  }
  void HandleChanged(const FText& Now) {
    if (!bSetting) OnTextChanged.ExecuteIfBound(Now);
  }
  bool Focused() const { return Text->HasKeyboardFocus(); }
  virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent&) override { return Focused() ? FReply::Handled() : FReply::Unhandled(); }
  virtual FReply OnKeyUp(const FGeometry&, const FKeyEvent&) override { return Focused() ? FReply::Handled() : FReply::Unhandled(); }
  virtual FReply OnKeyChar(const FGeometry&, const FCharacterEvent&) override { return Focused() ? FReply::Handled() : FReply::Unhandled(); }

  TSharedPtr<SMultiLineEditableText> Text;
  TSharedPtr<SGutter> Gutter;
  TSharedPtr<SScrollBar> VBar, HBar;
  FOnCyberlaneFieldChanged OnTextChanged;
  bool bReadOnly = false, bSetting = false;
};

/** A field of the editor with its label above (`.script-field`). */
TSharedRef<SWidget> Labelled(const FCyberlaneUiContext& Context, const TCHAR* Caption, const TSharedRef<SWidget>& Control) {
  const TSharedRef<STextBlock> Head = Label(Context);
  Head->SetText(CyberlaneUiText::Upper(Words(Caption)));
  return SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Context.Style->S1)[Head] + SVerticalBox::Slot().AutoHeight()[Control];
}

class SEditor final : public SCyberlaneScriptEditor {
public:
  SLATE_BEGIN_ARGS(SEditor) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext) {
    Context = &InContext;
    const FCyberlaneUiContext& C = InContext;
    const FCyberlaneUiStyle& S = *C.Style;
    const auto Send = [this](cl::view::Intent Intent) { Context->Send(Intent); };
    const auto Field = [this](const char* Which) {
      return FOnCyberlaneFieldChanged::CreateLambda([this, Which](const FText& Now) { Context->Send(cl::view::ScriptDraftField{Which, Utf8(Now)}); });
    };
    Title = Text(C, S.TBody, 700, S.CInk);
    Status = Text(C, S.TSmall, 400, S.CInk2);
    Status->SetAutoWrapText(true);
    Level.Select = SNew(SCyberlaneSelect).Context(&C).OnSelectionChanged_Lambda([this](int32 Index) {
      const std::string Id = Level.IdAt(Index);
      if (!Id.empty()) Context->Send(cl::view::ScriptDraftField{"level", Id});
    });
    SAssignNew(Name, SCyberlaneField).Context(&C).MaxLength(40).OnTextChanged(Field("name"));
    SAssignNew(Description, SCyberlaneField).Context(&C).MaxLength(400).OnTextChanged(Field("description"));
    SAssignNew(Params, SCyberlaneField).Context(&C).OnTextChanged(Field("params"));
    CyberlaneTooltip::SetText(*Name, Words(TEXT("1 to 40 lower-case letters, digits or dashes")));
    CyberlaneTooltip::SetText(*Params, Words(TEXT("Fixed with the package and read by the script as init.params, for example {\"lane\":\"mid\"}")));
    SAssignNew(ModuleName, SCyberlaneField).Context(&C).HintText(Words(TEXT("new-module.lua"))).IsMono(true)
        .OnTextCommitted_Lambda([this](const FText& Now, ETextCommit::Type How) {
          if (How == ETextCommit::OnEnter) AddModule();
        });
    SAssignNew(Code, SCodeArea).OnTextChanged_Lambda([this](const FText& Now) { Context->Send(cl::view::ScriptDraftText{Utf8(Now)}); });
    const TSharedRef<SCyberlaneButton> Check = SNew(SCyberlaneButton).Context(&C).Text(Words(TEXT("Check")))
        .OnClicked_Lambda([Send] { Send(cl::view::ScriptCheck{}); });
    CyberlaneTooltip::SetText(*Check, Words(TEXT("Loads the package in a script host and runs its on_start, as a match start would")));
    SAssignNew(Save, SCyberlaneButton).Context(&C).Text(Words(TEXT("Save"))).OnClicked_Lambda([Send] { Send(cl::view::ScriptSave{false}); });
    SAssignNew(SaveUse, SCyberlaneButton).Context(&C).Text(Words(TEXT("Save and use"))).Variant(ECyberlaneButtonVariant::Primary)
        .OnClicked_Lambda([Send] { Send(cl::view::ScriptSave{true}); });
    SAssignNew(AddButton, SCyberlaneButton).Context(&C).IsSmall(true).Text(Words(TEXT("Add module"))).OnClicked_Lambda([this] { AddModule(); });
    SAssignNew(RemoveButton, SCyberlaneButton).Context(&C).IsSmall(true).OnClicked_Lambda([Send] { Send(cl::view::ScriptModuleRemove{}); });

    const float Gap = S.S2;
    ChildSlot[SNew(SCyberlaneMenuBox)
                  .Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
                    CyberlaneUiBrushes::Fill(Paint, FCyberlaneUiStyle::Get().CBg);
                    return CyberlaneUiBrushes::Outline({Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity}, 1.f, FCyberlaneUiStyle::Get().CLineStrong);
                  })
                  .Padding(FMargin(S.S3))[
                      SNew(SVerticalBox) +
                      // The head: title and Close.
                      SVerticalBox::Slot().AutoHeight()[
                          SNew(SHorizontalBox) +
                          SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Title.ToSharedRef()] +
                          SHorizontalBox::Slot().AutoWidth()[SNew(SCyberlaneButton).Context(&C).Text(Words(TEXT("Close")))
                                                                 .OnClicked_Lambda([Send] { Send(cl::view::ScriptEditorClose{}); })]] +
                      // The fields, two to a row.
                      SVerticalBox::Slot().AutoHeight().Padding(0.f, Gap, 0.f, 0.f)[
                          SNew(SHorizontalBox) +
                          SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, S.S3 / 2.f, 0.f)[Labelled(C, TEXT("Name"), Name.ToSharedRef())] +
                          SHorizontalBox::Slot().FillWidth(1.f).Padding(S.S3 / 2.f, 0.f, 0.f, 0.f)[Labelled(C, TEXT("Level"), Level.Select.ToSharedRef())]] +
                      SVerticalBox::Slot().AutoHeight().Padding(0.f, Gap, 0.f, 0.f)[
                          SNew(SHorizontalBox) +
                          SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, S.S3 / 2.f, 0.f)[Labelled(C, TEXT("Description"), Description.ToSharedRef())] +
                          SHorizontalBox::Slot().FillWidth(1.f).Padding(S.S3 / 2.f, 0.f, 0.f, 0.f)[
                              Labelled(C, TEXT("Parameters (JSON, optional)"), Params.ToSharedRef())]] +
                      // The files.
                      SVerticalBox::Slot().AutoHeight().Padding(0.f, Gap, 0.f, 0.f)[
                          SNew(SCyberlaneMenuBox)
                              .Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
                                return CyberlaneUiBrushes::Outline(Paint, 1.f, FCyberlaneUiStyle::Get().CLine, CyberlaneUiBrushes::ESides::Bottom);
                              })[
                                  SNew(SHorizontalBox) +
                                  SHorizontalBox::Slot().AutoWidth()[SAssignNew(Tabs, SHorizontalBox)] +
                                  SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[
                                      SAssignNew(ModuleBox, SBox).WidthOverride(ModuleFieldWidth)[ModuleName.ToSharedRef()]] +
                                  SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S.S1, 0.f, 0.f, 0.f)[AddButton.ToSharedRef()] +
                                  SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S.S1, 0.f, 0.f, 0.f)[RemoveButton.ToSharedRef()]]] +
                      SVerticalBox::Slot().AutoHeight().Padding(0.f, Gap, 0.f, 0.f)[Code.ToSharedRef()] +
                      SVerticalBox::Slot().AutoHeight().Padding(0.f, Gap, 0.f, 0.f)[SNew(SBox).MinDesiredHeight(16.f)[Status.ToSharedRef()]] +
                      SVerticalBox::Slot().AutoHeight().Padding(0.f, Gap, 0.f, 0.f)[
                          SNew(SHorizontalBox) +
                          SHorizontalBox::Slot().AutoWidth()[Check] +
                          SHorizontalBox::Slot().AutoWidth().Padding(Gap, 0.f, 0.f, 0.f)[Save.ToSharedRef()] +
                          SHorizontalBox::Slot().AutoWidth().Padding(Gap, 0.f, 0.f, 0.f)[SaveUse.ToSharedRef()]]]];
  }

  virtual void Update(const FCyberlaneUiContext& Now, const cl::view::ScriptEditor& E) override {
    const FCyberlaneUiStyle& S = *Now.Style;
    if (TitleKept.Set(E.title)) Title->SetText(TitleKept.Get());
    const bool bNewSerial = !bShown || E.serial != Serial;
    if (bNewSerial) {
      bShown = true;
      Serial = E.serial;
      Name->SetText(CyberlaneUiText::Text(E.name));
      Description->SetText(CyberlaneUiText::Text(E.description));
      Params->SetText(CyberlaneUiText::Text(E.params));
      Code->SetReadOnly(E.readOnly);
      Code->Take(CyberlaneUiText::Text(E.text));
      if (E.goToLine > 0) Code->GoToLine(E.goToLine);
      ModuleName->SetText(FText::GetEmpty());
    }
    Name->SetEnabled(!E.readOnly);
    Description->SetEnabled(!E.readOnly);
    Params->SetEnabled(!E.readOnly);
    Level.Select->SetEnabled(!E.readOnly);
    Level.Show(E.levels);
    Code->ShowLines(E.lines, E.errorLine, CyberlaneUiText::Text(E.errorTip));
    ShowTabs(E);
    const EVisibility Editable = E.readOnly ? EVisibility::Collapsed : EVisibility::Visible;
    ModuleBox->SetVisibility(Editable);
    AddButton->SetVisibility(Editable);
    RemoveButton->SetVisibility(E.removeModule.empty() ? EVisibility::Collapsed : EVisibility::Visible);
    if (RemoveKept.Set(E.removeModule)) RemoveButton->SetText(RemoveKept.Get());
    Save->SetVisibility(Editable);
    SaveUse->SetVisibility(Editable);
    if (StatusKept.Set(E.status)) Status->SetText(StatusKept.Get());
    const bool bBad = E.statusKind == cl::view::ScriptStatus::Bad;
    Status->SetColorAndOpacity(bBad ? S.CBad : E.statusKind == cl::view::ScriptStatus::Ok ? S.COk : S.CInk2);
    Status->SetFont(S.Text(S.TSmall, bBad ? 600 : 400));
  }

private:
  void AddModule() {
    Context->Send(cl::view::ScriptModuleAdd{Utf8(ModuleName->GetText())});
  }

  /** The tabs are made again when the files, the open one or the error's file changed. */
  void ShowTabs(const cl::view::ScriptEditor& E) {
    std::string Signature;
    for (const cl::view::ScriptTab& Tab : E.tabs) {
      Signature.append(Tab.file).append(Tab.current ? "*" : "").append(Tab.error ? "!" : "").push_back('\n');
    }
    if (Signature == TabsShown) return;
    TabsShown = Signature;
    Tabs->ClearChildren();
    for (const cl::view::ScriptTab& Tab : E.tabs) {
      const std::string File(Tab.file);
      Tabs->AddSlot().AutoWidth()[SNew(SFileTab).Context(Context).Text(CyberlaneUiText::Text(Tab.label)).IsCurrent(Tab.current).IsError(Tab.error)
                                      .OnClicked_Lambda([this, File] { Context->Send(cl::view::ScriptDraftFile{File}); })];
    }
  }

  const FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<STextBlock> Title, Status;
  TSharedPtr<SCyberlaneField> Name, Description, Params, ModuleName;
  FViewSelect Level;
  TSharedPtr<SHorizontalBox> Tabs;
  TSharedPtr<SBox> ModuleBox;
  TSharedPtr<SCyberlaneButton> AddButton, RemoveButton, Save, SaveUse;
  TSharedPtr<SCodeArea> Code;
  CyberlaneUiText::FKept TitleKept, StatusKept, RemoveKept;
  std::string TabsShown;
  uint32 Serial = 0;
  bool bShown = false;
};

}  // namespace ScriptEditor

TSharedRef<CyberlaneMenu::SCyberlaneScriptEditor> CyberlaneMenu::MakeScriptEditor(FCyberlaneUiContext& Context) {
  return SNew(ScriptEditor::SEditor, Context);
}
