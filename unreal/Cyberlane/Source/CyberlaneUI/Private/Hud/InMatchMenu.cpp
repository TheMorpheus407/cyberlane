// The settings menu inside a match. Design: docs/unreal/modules/ui/hud.md, section InMatchMenu.cpp. Browser
// reference: game/hud/settingsMenu.ts, ui/hud-dialogs.css:121-142.
//
// Unlike the HUD's painted elements this one is composed of the shared controls: its rows are operated with the
// pointer and the keyboard. The frame and the dialog head are painted under them. The rows come from
// Frame::settings by id, in the sheet's order; a setting the view does not list has no row.
// Two parts are the menus' (ui/menus.md) and have their places here, empty until those panels exist: the key list
// inside the "Keys" fold (KeysPlace) and the sound panel under "Sound" (SoundPlace). The graphics rows and the
// fullscreen button are the Settings module's and are not built here.
#include "Common/SButton.h"
#include "Common/SCheck.h"
#include "Common/SFold.h"
#include "Common/SScroll.h"
#include "Common/SSlider.h"
#include "Common/UiText.h"
#include "HudDialog.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace InMatchMenu {

// hud-dialogs.css:121-142; px unless said.
constexpr float TopUnits = 43.f;
constexpr float WidthPx = 370.f, WidthVw = 31.f;
constexpr float BodyPad = 12.f, RowGap = 8.f, ButtonAbove = 4.f;
constexpr float SliderPx = 220.f, SliderVw = 40.f;
constexpr float TitlePadBottom = 4.f, TitleLine = 1.2f;

/** The toggles of the menu by the view's ids, in the sheet's order; Keys: the row stands inside the "Keys" fold. */
struct FToggle {
  const char* Id;
  bool bInKeys;
};
constexpr FToggle Toggles[] = {{"mouseCapture", false},  {"edgePan", false},       {"quickCast", false},
                               {"lastHitMarker", false}, {"damageNumbers", false}, {"screenShake", false},
                               {"ultimateCutIn", false}, {"reducedMotion", false}, {"attackMoveClick", true}};
/** How many of the toggles stand above the pan speed's row. */
constexpr int32 TogglesAboveSlider = 3;
constexpr char PanSpeedId[] = "panSpeed";

const cl::view::Setting* Find(const cl::view::Frame& Frame, cl::view::Text Id) {
  for (const cl::view::Setting& Setting : Frame.settings.settings)
    if (Setting.id == Id) return &Setting;
  return nullptr;
}

/** A section title: mono 650, --t-small, accent, a line under it. */
class STitle final : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(STitle) {}
  SLATE_END_ARGS()
  void Construct(const FArguments&, const FCyberlaneUiContext& InContext, const FString& InText) {
    Context = &InContext;
    Text = InText;
  }

private:
  virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1.0, Context->Style->TSmall * TitleLine + TitlePadBottom + 1.f); }
  virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& InStyle,
                        bool) const override {
    using namespace CyberlaneHudPaint;
    const FSurface Surface{Out, Layer, Geometry, *Context, InStyle.GetColorAndOpacityTint().A};
    const FVector2D Size = Geometry.GetLocalSize();
    const float Line = Context->Style->TSmall * TitleLine;
    CyberlaneHudPaint::Text(Surface, FVector2D(0.0, Line * 0.5), Text, FInk(Context->Style->Mono(Context->Style->TSmall, 650), Context->Style->CAccent), EAlign::Start,
                            EAlign::Centre);
    Fill(Surface, FSlateRect(0.f, Size.Y - 1.f, Size.X, Size.Y), Context->Style->HudBorder);
    return Layer + 1;
  }
  const FCyberlaneUiContext* Context = nullptr;
  FString Text;
};

/** The menu: frame and head painted, the rows as controls in a scrolling column under the head. */
class SMenu final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SMenu) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, const FCyberlaneUiContext& InContext) {
    Context = &InContext;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
    const TSharedRef<SVerticalBox> KeyRows = SNew(SVerticalBox);
    auto AddRow = [](const TSharedRef<SVerticalBox>& Into, const TSharedRef<SWidget>& Row, float Above = 0.f) {
      Into->AddSlot().AutoHeight().Padding(0.f, Above, 0.f, RowGap)[Row];
    };
    auto MakeToggle = [&](int32 Index) {
      const std::string Id = Toggles[Index].Id;
      SAssignNew(Checks[Index], SCyberlaneCheck).Context(&InContext).OnCheckChanged_Lambda([this, Id](bool bOn) { Context->Send(cl::view::SettingSet{Id, bOn}); });
      return Checks[Index].ToSharedRef();
    };
    for (int32 Index = 0; Index < TogglesAboveSlider; ++Index) AddRow(Rows, MakeToggle(Index));
    // The pan speed: label, slider, the value as the view words it.
    AddRow(Rows, SAssignNew(PanRow, SHorizontalBox)
                     + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, RowGap, 0.f)[SAssignNew(PanLabel, STextBlock).ColorAndOpacity(Style.CInk)]
                     + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, RowGap, 0.f)
                           [SNew(SBox).MaxDesiredWidth(FMath::Min(SliderPx, InContext.Scale.Vw(SliderVw)))
                                [SAssignNew(PanSlider, SCyberlaneSlider).Context(&InContext).OnValueChanged_Lambda([this](float Value) {
                                  Context->Send(cl::view::SettingSet{PanSpeedId, false, Value});
                                })]]
                     + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(PanValue, STextBlock).ColorAndOpacity(Style.CInk)]);
    for (int32 Index = TogglesAboveSlider; Index < UE_ARRAY_COUNT(Toggles); ++Index) AddRow(Toggles[Index].bInKeys ? KeyRows : Rows, MakeToggle(Index));
    // "Keys" and "Sound" are the widget's own (hud.md marks them).
    KeyRows->InsertSlot(0).AutoHeight().Padding(0.f, 0.f, 0.f, RowGap)[SAssignNew(KeysPlace, SBox)];
    AddRow(Rows, SNew(SCyberlaneFold).Context(&InContext).Summary()[SNew(STitle, InContext, FString(TEXT("Keys")))][KeyRows]);
    AddRow(Rows, SNew(STitle, InContext, FString(TEXT("Sound"))));
    AddRow(Rows, SAssignNew(SoundPlace, SBox));
    Rows->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, ButtonAbove, 0.f, 0.f)
        [SNew(SCyberlaneButton).Context(&InContext).Variant(ECyberlaneButtonVariant::Danger).Text(FText::FromString(TEXT("Leave match"))).OnClicked_Lambda([this] {
          Context->Send(cl::view::LeaveMatch{});
        })];
    ChildSlot.Padding(1.f, 1.f + CyberlaneHudDialog::HeadHeight(InContext), 1.f, 1.f)
        [SNew(SCyberlaneScroll).Context(&InContext)[SNew(SBox).Padding(BodyPad)[Rows]]];
  }

  /** The rows follow the frame's settings; every setter compares, so this runs every frame. */
  void Take(const FCyberlaneUiContext& InContext) {
    const cl::view::Frame& Frame = *InContext.Frame;
    const FSlateFontInfo Body = InContext.Style->Text(InContext.Scale.Text);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Toggles); ++Index) {
      const cl::view::Setting* Setting = Find(Frame, Toggles[Index].Id);
      Checks[Index]->SetVisibility(Setting ? EVisibility::Visible : EVisibility::Collapsed);
      if (!Setting) continue;
      Checks[Index]->SetIsChecked(Setting->on);
      if (Labels[Index].Set(Setting->label)) Checks[Index]->SetLabel(Labels[Index].Get());
    }
    const cl::view::Setting* Pan = Find(Frame, PanSpeedId);
    PanRow->SetVisibility(Pan ? EVisibility::Visible : EVisibility::Collapsed);
    if (Pan) {
      PanSlider->SetRange(Pan->min, Pan->max, Pan->step);
      PanSlider->SetValue(Pan->value);
      if (PanText.Set(Pan->label)) PanLabel->SetText(PanText.Get());
      if (PanShown.Set(Pan->valueText)) PanValue->SetText(PanShown.Get());
      PanLabel->SetFont(Body);
      PanValue->SetFont(InContext.Style->Mono(InContext.Scale.Text));
    }
  }

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& InStyle,
                        bool bParentEnabled) const override {
    using namespace CyberlaneHudPaint;
    const FSurface Surface{Out, Layer, Geometry, *Context, InStyle.GetColorAndOpacityTint().A};
    const FVector2D Size = Geometry.GetLocalSize();
    const FSlateRect Dialog(0.f, 0.f, Size.X, Size.Y);
    Frame(Surface, Dialog);
    static const FString Title(TEXT("Settings"));
    CyberlaneHudDialog::DrawHead(Surface, Dialog.InsetBy(1.f), Title, false, Pointer);
    return SCompoundWidget::OnPaint(Args, Geometry, Culling, Out, Surface.Layer + 2, InStyle, bParentEnabled);
  }

  FSlateRect CloseBox(const FGeometry& Geometry) const {
    const FVector2D Size = Geometry.GetLocalSize();
    return CyberlaneHudDialog::CloseBox(*Context, FSlateRect(0.f, 0.f, Size.X, Size.Y).InsetBy(1.f));
  }

  // The head's close button is painted; the menu itself answers its pointer. Nothing reaches the field through the menu.
  virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override {
    Pointer.Move(Geometry, Event);
    return FReply::Handled();
  }
  virtual void OnMouseLeave(const FPointerEvent& Event) override {
    SCompoundWidget::OnMouseLeave(Event);
    Pointer.Leave();
  }
  virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override {
    if (Event.GetEffectingButton() == EKeys::LeftMouseButton) Pointer.Press(Geometry, Event);
    return FReply::Handled();
  }
  virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override {
    if (Event.GetEffectingButton() == EKeys::LeftMouseButton && Pointer.bDown) {
      Pointer.Move(Geometry, Event);
      if (Pointer.Clicked(CloseBox(Geometry))) CyberlaneHudDialog::OpenOf(*Context).bMenu = false;
      Pointer.Release();
    }
    return FReply::Handled();
  }
  virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }

  const FCyberlaneUiContext* Context = nullptr;
  CyberlaneHudDialog::FPointer Pointer;
  TSharedPtr<SCyberlaneCheck> Checks[UE_ARRAY_COUNT(Toggles)];
  CyberlaneUiText::FKept Labels[UE_ARRAY_COUNT(Toggles)];
  TSharedPtr<SHorizontalBox> PanRow;
  TSharedPtr<STextBlock> PanLabel, PanValue;
  TSharedPtr<SCyberlaneSlider> PanSlider;
  CyberlaneUiText::FKept PanText, PanShown;
  /** Where the menus' key list and sound panel go (ui/menus.md, KeyPanel and SoundPanel). */
  TSharedPtr<SBox> KeysPlace, SoundPlace;
};

/** The screen: it fills its slot and stands the menu at the right edge under the tools, as high as its rows up to the sheet's limit. */
class SScreen final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SScreen) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, const FCyberlaneUiContext& InContext) {
    Context = &InContext;
    SetVisibility(EVisibility::SelfHitTestInvisible);
    ChildSlot[SAssignNew(Menu, SMenu, InContext)];
    Menu->SetVisibility(EVisibility::Collapsed);
  }

  void Update(const FCyberlaneUiContext& InContext) {
    const bool bOpen = InContext.Open.bMenu;
    Menu->SetVisibility(bOpen ? EVisibility::Visible : EVisibility::Collapsed);
    if (bOpen) Menu->Take(InContext);
  }

private:
  virtual void OnArrangeChildren(const FGeometry& Geometry, FArrangedChildren& Arranged) const override {
    if (!Arranged.Accepts(Menu->GetVisibility())) return;
    const FCyberlaneUiScale& Scale = Context->Scale;
    const FVector2D Size = Geometry.GetLocalSize();
    const float Width = FMath::Min(WidthPx, Scale.Vw(WidthVw));
    const float Top = Scale.Edge + TopUnits * Scale.Unit;
    const float Height = FMath::Min(static_cast<float>(Menu->GetDesiredSize().Y), static_cast<float>(Size.Y) - Scale.Edge - Top);
    Arranged.AddWidget(Geometry.MakeChild(Menu.ToSharedRef(), FVector2f(Width, FMath::Max(0.f, Height)),
                                          FSlateLayoutTransform(FVector2f(static_cast<float>(Size.X) - Scale.Edge - Width, Top))));
  }
  virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

  const FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<SMenu> Menu;
};

void Update(SWidget& Screen, const FCyberlaneUiContext& Context) {
  static_cast<SScreen&>(Screen).Update(Context);
}

TSharedRef<SWidget> Make(FCyberlaneUiContext& Context) {
  return SNew(SScreen, Context);
}

}  // namespace InMatchMenu

CYBERLANE_REGISTER(Screen, InMatchMenu) {
  Registry.Add(TEXT("InMatchMenu"), FCyberlaneScreenEntry{16, &InMatchMenu::Make, &CyberlaneHud::InMatch, &InMatchMenu::Update});
}
