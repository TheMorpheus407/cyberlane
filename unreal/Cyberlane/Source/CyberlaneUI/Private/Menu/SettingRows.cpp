// The row stack and the three controls bound to a setting of the view (SettingRows.h).
// Design: docs/unreal/modules/ui/menus.md, sections SettingsPanel.cpp, SoundPanel.cpp, KeyPanel.cpp.
// Browser reference: menu/settingsPanel.ts, audio/panel.ts (each control stores and applies on every change).
#include "SettingRows.h"

#include "Common/STooltip.h"

namespace CyberlaneMenu {

void SCyberlaneRowStack::Construct(const FArguments& InArgs) {
  Gap = InArgs._Gap;
  SetVisibility(EVisibility::SelfHitTestInvisible);
  ChildSlot[SAssignNew(Box, SVerticalBox)];
}

void SCyberlaneRowStack::Add(const TSharedRef<SWidget>& Row, float ExtraAbove, EHorizontalAlignment Align) {
  FRow& Added = Rows.Emplace_GetRef();
  Added.ExtraAbove = ExtraAbove;
  Box->AddSlot().AutoHeight().HAlign(Align).Padding(0.f, Rows.Num() > 1 ? Gap + ExtraAbove : 0.f, 0.f, 0.f).Expose(Added.Slot)[Row];
}

void SCyberlaneRowStack::Clear() {
  Box->ClearChildren();
  Rows.Reset();
}

void SCyberlaneRowStack::Settle() {
  bool bAnyAbove = false;
  for (const FRow& Row : Rows) {
    const bool bShown = Row.Slot->GetWidget()->GetVisibility() != EVisibility::Collapsed;
    // The slot compares: a padding it already has changes nothing.
    Row.Slot->SetPadding(FMargin(0.f, bShown && bAnyAbove ? Gap + Row.ExtraAbove : 0.f, 0.f, 0.f));
    bAnyAbove |= bShown;
  }
}

TSharedRef<SWidget> UpToWidth(float MaxWidth, const TSharedRef<SWidget>& Content) {
  return SNew(SHorizontalBox).Visibility(EVisibility::SelfHitTestInvisible) + SHorizontalBox::Slot().FillWidth(1.f).MaxWidth(MaxWidth)[Content];
}

TSharedRef<SWidget> FSettingToggle::Make(FCyberlaneUiContext& Context, cl::view::Text InId, const FText& Caption) {
  Id = InId;
  return SAssignNew(Check, SCyberlaneCheck).Context(&Context).Label(Caption).OnCheckChanged_Lambda([Ui = &Context, Sent = Id](bool bOn) {
    cl::view::SettingSet Set;
    Set.id = Sent;
    Set.on = bOn;
    Ui->Send(Set);
  });
}

void FSettingToggle::Show(const cl::view::Frame& Frame) {
  const cl::view::Setting* Setting = FindSetting(Frame, Id);
  Check->SetVisibility(Setting ? EVisibility::Visible : EVisibility::Collapsed);
  if (Setting) Check->SetIsChecked(Setting->on);
}

TSharedRef<SWidget> FSettingSlider::Make(FCyberlaneUiContext& Context, cl::view::Text InId) {
  Id = InId;
  Readout.bCollapseWhenEmpty = false;
  return SAssignNew(Slider, SCyberlaneSlider).Context(&Context).OnValueChanged_Lambda([Ui = &Context, Sent = Id](float Value) {
    cl::view::SettingSet Set;
    Set.id = Sent;
    Set.value = Value;
    Ui->Send(Set);
  });
}

void FSettingSlider::Show(const cl::view::Frame& Frame) {
  const cl::view::Setting* Setting = FindSetting(Frame, Id);
  if (Row) Row->SetVisibility(Setting ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
  if (!Setting) return;
  Slider->SetRange(Setting->min, Setting->max, Setting->step);
  // While the player drags, the slider keeps its own value (SetValue ignores the view's, which is a frame behind).
  Slider->SetValue(Setting->value);
  Readout.Show(Setting->valueText);
}

TSharedRef<SWidget> FSettingSelect::Make(FCyberlaneUiContext& Context, cl::view::Text InId) {
  Id = InId;
  Choices = MakeShared<FViewSelect>();
  return SAssignNew(Choices->Select, SCyberlaneSelect).Context(&Context).OnSelectionChanged_Lambda([Ui = &Context, Sent = Id, Shown = Choices.ToSharedRef()](int32 Index) {
    cl::view::SettingSet Set;
    Set.id = Sent;
    Set.choice = Shown->IdAt(Index);
    Ui->Send(Set);
  });
}

void FSettingSelect::Show(const cl::view::Frame& Frame) {
  const cl::view::Setting* Setting = FindSetting(Frame, Id);
  if (Row) Row->SetVisibility(Setting ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
  if (!Setting) return;
  Choices->Show(Setting->choices);
  const int32 Chosen = SelectedIndex(Setting->choices);
  if (Tip.Set(Chosen == INDEX_NONE ? cl::view::Text() : Setting->choices[Chosen].tip)) CyberlaneTooltip::SetText(*Choices->Select, Tip.Get());
}

}  // namespace CyberlaneMenu
