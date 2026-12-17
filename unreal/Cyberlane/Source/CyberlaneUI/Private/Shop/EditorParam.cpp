// One setting of a block in the Program editor, in its six kinds, and the number control they share with the
// header's proc row.
// Design: docs/unreal/modules/ui/shop.md, section EditorParam.cpp.
// Browser reference: packages/client/src/shop/editor.ts (numberControl, paramRow, amountControl), editorNumbers.ts
// (the slider's positions and scales, translated function for function), shop/editor.css (.ed-param and below).
#include "Common/SCheck.h"
#include "Common/SSelect.h"
#include "Common/SSlider.h"
#include "Common/STooltip.h"
#include "Editor.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"

namespace EditorParam {
namespace {
using cl::view::ParamKind;
using EScale = cl::view::EditorParam::Scale;

constexpr int32 CurvedPositions = 200;  // editorNumbers.ts SLIDER_STEPS
constexpr float ControlHeight = 24.f;
constexpr float ControlPx = 12.f;
constexpr double ChipFlashSeconds = 0.65;
constexpr int32 KeyLimit = 24;

// editorNumbers.ts tidy: floating point noise out.
double Tidy(double Value) {
  return FMath::RoundToDouble(Value * 1e6) / 1e6;
}

// editorNumbers.ts decimals: the decimals a step or a minimum is written with (the values arrive as floats).
int32 Decimals(double Value) {
  double Scaled = FMath::Abs(Value);
  for (int32 Places = 0; Places < 6; ++Places, Scaled *= 10.) {
    if (FMath::Abs(Scaled - FMath::RoundToDouble(Scaled)) < 1e-4) return Places;
  }
  return 6;
}

// editorNumbers.ts snapNice: two meaningful digits or so.
double SnapNice(double Value) {
  const double Size = FMath::Abs(Value);
  const double Quantum = Size < 1. ? 0.05 : Size < 10. ? 0.1 : Size < 100. ? 1. : Size < 1000. ? 5. : 10.;
  return FMath::RoundToDouble(Value / Quantum) * Quantum;
}

bool Parse(const FString& Text, double& Out) {
  const FString Plain = Text.TrimStartAndEnd().Replace(TEXT(","), TEXT("."));
  return !Plain.IsEmpty() && FCString::IsNumeric(*Plain) && LexTryParseString(Out, *Plain) && FMath::IsFinite(Out);
}

// "30%" for 0.3, "2.5%" for 0.025: one decimal at most.
FString Percent(double Share) {
  return EditorParts::NumberText(FMath::RoundToDouble(Share * 1000.) / 10.) + TEXT("%");
}

FEditorNumberModel NumberOf(const cl::view::EditorParam& Param) {
  FEditorNumberModel Model;
  Model.Value = Param.value;
  Model.Min = Param.min;
  Model.Max = Param.max;
  Model.Step = Param.step;
  Model.Scale = Param.scale;
  Model.bWhole = Param.whole;
  Model.bPercent = Param.percent;
  Model.Unit = Param.unit;
  Model.bOptional = Param.optional;
  Model.bSet = Param.set;
  return Model;
}

uint32 HashOf(cl::view::Text Value) {
  return FCrc::MemCrc32(Value.data(), static_cast<int32>(Value.size()));
}

// A key as the rules take it: lower case, a to z, digits and `_`, at most 24.
FString SanitiseKey(const FString& Typed) {
  FString Clean = Typed.ToLower().Left(KeyLimit);
  for (TCHAR& Char : Clean) {
    if (!((Char >= TEXT('a') && Char <= TEXT('z')) || FChar::IsDigit(Char) || Char == TEXT('_'))) Char = TEXT('_');
  }
  return Clean;
}
}  // namespace
}  // namespace EditorParam

// ---- SEditorNumber

void SEditorNumber::Construct(const FArguments& InArgs) {
  Host = InArgs._Host;
  OnChanged = InArgs._OnChanged;
  const FCyberlaneUiStyle& Style = Host->Style();
  constexpr float PartGap = 6.f, FieldWidth = 66.f, SliderLeast = 50.f, UnitLeast = 22.f, UnitMost = 110.f, UnitPx = 11.f;
  const TSharedRef<SHorizontalBox> Parts = SNew(SHorizontalBox);
  if (InArgs._HasBox) {
    Parts->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, PartGap, 0.f)[
        SAssignNew(Box, SCyberlaneCheck).Context(Host->Env->Ui).OnCheckChanged_Lambda([this](bool bOn) {
          // Switching it on takes the value shown; off removes the setting.
          OnChanged.ExecuteIfBound(bOn, static_cast<float>(Shown));
        })];
    CyberlaneTooltip::SetText(*Box, InArgs._BoxTip);
  }
  SAssignNew(Dimmed, SHorizontalBox) +
      SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
          SNew(SBox).MinDesiredWidth(SliderLeast)[
              SAssignNew(Slider, SCyberlaneSlider).Context(Host->Env->Ui).MinValue(0.f).MaxValue(1.f).StepSize(1.f).OnValueChanged(this, &SEditorNumber::HandleSlider)]] +
      SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(PartGap, 0.f, 0.f, 0.f)[
          SNew(SBox).WidthOverride(FieldWidth)[
              SAssignNew(Field, SEditorField)
                  .Host(Host)
                  .Font(Style.Text(EditorParam::ControlPx))
                  .MinHeight(EditorParam::ControlHeight)
                  .Padding(FMargin(4.f, 2.f))
                  .IsNumber(true)
                  .IsRightAligned(true)
                  .OnChanged(this, &SEditorNumber::HandleTyped)
                  .OnCommitted(this, &SEditorNumber::HandleCommitted)
                  .OnStep(this, &SEditorNumber::HandleStep)]];
  if (InArgs._HasUnit) {
    Dimmed->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(PartGap, 0.f, 0.f, 0.f)[
        SNew(SBox).MinDesiredWidth(UnitLeast).MaxDesiredWidth(UnitMost)[SAssignNew(Unit, SShopLabel).Font(Style.Text(UnitPx)).ColorAndOpacity(Style.CInk2).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]];
  }
  Parts->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Dimmed.ToSharedRef()];
  ChildSlot[Parts];
}

int32 SEditorNumber::Positions() const {
  if (Model.Scale != EditorParam::EScale::Linear) return EditorParam::CurvedPositions;
  const double Step = Model.Step > 0.f ? Model.Step : 1.;
  return FMath::Max(1, FMath::CeilToInt32((static_cast<double>(Model.Max) - Model.Min) / Step - 1e-9));
}

double SEditorNumber::Clamped(double Value) const {
  double Held = FMath::Clamp(Value, static_cast<double>(Model.Min), static_cast<double>(Model.Max));
  if (Model.bWhole) Held = FMath::Clamp(FMath::RoundToDouble(Held), static_cast<double>(Model.Min), static_cast<double>(Model.Max));
  return EditorParam::Tidy(Held);
}

int32 SEditorNumber::PositionOf(double Value) const {
  const double Min = Model.Min, Max = Model.Max;
  const double Held = FMath::Clamp(Value, Min, Max);
  if (Model.Scale == EditorParam::EScale::Linear) {
    const double Step = Model.Step > 0.f ? Model.Step : 1.;
    return FMath::Min(Positions(), FMath::RoundToInt32((Held - Min) / Step));
  }
  // Log needs a range above 0 and sqrt a range that is one: the client chooses them so; a degenerate one sits at 0.
  double Share = 0.;
  if (Model.Scale == EditorParam::EScale::Log) {
    if (Min > 0. && Max > Min) Share = FMath::Loge(Held / Min) / FMath::Loge(Max / Min);
  } else if (Max > Min) {
    Share = FMath::Sqrt((Held - Min) / (Max - Min));
  }
  return FMath::RoundToInt32(Share * EditorParam::CurvedPositions);
}

double SEditorNumber::ValueAt(int32 Position) const {
  const double Min = Model.Min, Max = Model.Max;
  if (Model.Scale == EditorParam::EScale::Linear) {
    const double Step = Model.Step > 0.f ? Model.Step : 1.;
    const int32 Index = FMath::Clamp(Position, 0, Positions());
    const double Places = FMath::Pow(10., FMath::Max(EditorParam::Decimals(Step), EditorParam::Decimals(Min)));
    return Clamped(FMath::RoundToDouble((Min + Index * Step) * Places) / Places);
  }
  const double Share = FMath::Clamp(static_cast<double>(Position) / EditorParam::CurvedPositions, 0., 1.);
  if (Share <= 0.) return Min;
  if (Share >= 1.) return Max;
  const double Raw = Model.Scale == EditorParam::EScale::Log && Min > 0. ? Min * FMath::Pow(Max / Min, Share) : Min + (Max - Min) * Share * Share;
  return Clamped(EditorParam::SnapNice(Raw));
}

void SEditorNumber::ShowValue(double Value, bool bWriteField) {
  Shown = Value;
  Slider->SetValue(static_cast<float>(PositionOf(Value)));
  Field->SetText(EditorParts::NumberText(Value), bWriteField);
  if (!Unit) return;
  // The unit reads the value as a percentage where the setting is a share, followed by what the unit adds.
  if (Model.bPercent) {
    const FString Text = EditorParam::Percent(Value) + CyberlaneUiText::String(Model.Unit);
    if (!Unit->GetText().ToString().Equals(Text, ESearchCase::CaseSensitive)) Unit->SetText(FText::FromString(Text));
  } else {
    Unit->Show(Model.Unit);
  }
}

void SEditorNumber::Set(const FEditorNumberModel& InModel, bool bEnabled) {
  const bool bRange = !bModelSet || InModel.Min != Model.Min || InModel.Max != Model.Max || InModel.Step != Model.Step || InModel.Scale != Model.Scale;
  const bool bUnitKind = !bModelSet || InModel.bPercent != Model.bPercent;
  Model = InModel;
  bModelSet = true;
  if (bRange) Slider->SetRange(0.f, static_cast<float>(Positions()), 1.f);
  if (bUnitKind && Unit && Model.bPercent) Unit->SetText(FText::GetEmpty());
  // A value the player is still sending is not replaced by the frame before it.
  if (!bPending) ShowValue(Model.Value, false);
  if (Box) Box->SetIsChecked(Model.bSet);
  const bool bOn = !Model.bOptional || Model.bSet;
  if (Box) Box->SetEnabled(bEnabled);
  // An optional number that is off still shows its value, disabled and dim.
  constexpr float OffOpacity = 0.4f, ReadOnlySliderOpacity = 0.55f;
  Dimmed->SetEnabled(bEnabled && bOn);
  Dimmed->SetRenderOpacity(bOn ? 1.f : OffOpacity);
  Slider->SetRenderOpacity(bEnabled ? 1.f : ReadOnlySliderOpacity);
  bEnabledNow = bEnabled && bOn;
}

void SEditorNumber::Flush() {
  if (!bPending) return;
  bPending = false;
  OnChanged.ExecuteIfBound(true, static_cast<float>(Pending));
}

void SEditorNumber::TakeFocus() {
  Field->TakeFocus();
}

void SEditorNumber::Tell(double Value) {
  // At most one change per frame goes out: a drag crosses many positions between two frames.
  Pending = Value;
  bPending = true;
}

void SEditorNumber::HandleSlider(float Position) {
  const double Value = ValueAt(FMath::RoundToInt32(Position));
  Field->SetIsBad(false);
  ShowValue(Value, true);
  Tell(Value);
}

void SEditorNumber::HandleTyped(const FString& Text) {
  // While typing a value is taken only when it is a number inside the range (and whole, where the setting is);
  // the field's own text is left as typed.
  double Value = 0.;
  const bool bValid = EditorParam::Parse(Text, Value) && Value >= Model.Min && Value <= Model.Max && (!Model.bWhole || Value == FMath::RoundToDouble(Value));
  Field->SetIsBad(!bValid);
  if (!bValid) return;
  ShowValue(EditorParam::Tidy(Value), false);
  Tell(Shown);
}

void SEditorNumber::HandleCommitted(const FString& Text) {
  // Enter or leaving: outside the range is clamped, no number goes back to the last value; both flash.
  double Value = 0.;
  const bool bNumber = EditorParam::Parse(Text, Value);
  const double Result = bNumber ? Clamped(Value) : Shown;
  if (!bNumber || Result != EditorParam::Tidy(Value)) Field->Flash();
  Field->SetIsBad(false);
  const bool bChanged = Result != Shown;
  ShowValue(Result, true);
  if (bChanged || !bNumber) Tell(Result);
}

void SEditorNumber::HandleStep(int32 Direction) {
  if (!bEnabledNow) return;
  const double Step = Model.Scale == EditorParam::EScale::Linear && Model.Step > 0.f ? Model.Step : 1.;
  const double Value = Clamped(Shown + Direction * Step);
  Field->SetIsBad(false);
  ShowValue(Value, true);
  Tell(Value);
}

// ---- SEditorParam

void SEditorParam::Construct(const FArguments& InArgs, const cl::view::EditorParam& First, const std::string& InPath) {
  Host = InArgs._Host;
  OnHint = InArgs._OnHint;
  Path = InPath;
  Name.assign(First.param);
  SettingKind = First.kind;
  bInert = !First.inert.empty();
  const FCyberlaneUiStyle& Style = Host->Style();
  constexpr float LabelShare = 0.36f, LabelLeast = 96.f, ColumnGap = 8.f, WhyPx = 11.f, InertOpacity = 0.6f;
  Label = SShopLabel::Line(Style.Text(EditorParam::ControlPx), Style.CInk2);
  const TSharedRef<SWidget> Control = SAssignNew(ControlBox, SBox)[MakeControl(First)];
  TSharedRef<SWidget> Row = SNullWidget::NullWidget;
  if (SettingKind == cl::view::ParamKind::Amount) {
    // An amount takes the card's full width: the label on top, the control under it, indented.
    Row = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Label.ToSharedRef()] + SVerticalBox::Slot().AutoHeight().Padding(10.f, 2.f, 0.f, 0.f)[Control];
  } else {
    Row = SNew(SHorizontalBox) +
          SHorizontalBox::Slot().FillWidth(LabelShare).VAlign(VAlign_Center).Padding(0.f, 0.f, ColumnGap, 0.f)[SNew(SBox).MinDesiredWidth(LabelLeast)[Label.ToSharedRef()]] +
          SHorizontalBox::Slot().FillWidth(1.f - LabelShare).VAlign(VAlign_Center)[Control];
  }
  // The reason of a setting that does nothing here stands under it, over the full width.
  InertWhy = SShopLabel::Wrapped(Style.Text(WhyPx), Style.CInk2, 1.35f);
  InertWhy->CollapseWhenEmpty(true);
  if (bInert) {
    Label->SetRenderOpacity(InertOpacity);
    ControlBox->SetRenderOpacity(InertOpacity);
  }
  ChildSlot.Padding(3.f, 1.f)[SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Row] +
                              SVerticalBox::Slot().AutoHeight().Padding(6.f, 0.f, 0.f, bInert ? 3.f : 0.f)[InertWhy.ToSharedRef()]];
}

TSharedRef<SWidget> SEditorParam::MakeControl(const cl::view::EditorParam& First) {
  using cl::view::ParamKind;
  const FCyberlaneUiStyle& Style = Host->Style();
  const FCyberlaneUiContext* Ui = Host->Env->Ui;
  switch (First.kind) {
    case ParamKind::Number:
      return SAssignNew(Number, SEditorNumber)
          .Host(Host)
          .HasBox(First.optional)
          .BoxTip(FText::FromString(FString::Printf(TEXT("Use \"%s\""), *CyberlaneUiText::String(First.label))))
          .OnChanged_Lambda([this](bool bSet, float Value) { Host->Send(cl::view::EditorSetNumber{Path, Name, bSet, Value}); });
    case ParamKind::Enum:
      return SNew(SBox).HeightOverride(EditorParam::ControlHeight)[SAssignNew(Select, SCyberlaneSelect).Context(Ui).OnSelectionChanged_Lambda([this](int32 Index) {
        if (OptionValues.IsValidIndex(Index)) Host->Send(cl::view::EditorSetOption{Path, Name, OptionValues[Index]});
      })];
    case ParamKind::Bool:
      // The word beside the box is part of the click target.
      return SNew(SBox).HAlign(HAlign_Left)[SAssignNew(Check, SCyberlaneCheck).Context(Ui).OnCheckChanged_Lambda([this](bool bOn) {
        Host->Send(cl::view::EditorSetBool{Path, Name, bOn});
      })];
    case ParamKind::Key:
      return SAssignNew(KeyField, SEditorField)
          .Host(Host)
          .Font(Style.Mono(EditorParam::ControlPx))
          .MinHeight(EditorParam::ControlHeight)
          .HintText(FText::FromString(TEXT("lower_case_name")))
          .Sanitise(&EditorParam::SanitiseKey)
          .OnChanged_Lambda([this](const FString& Text) { Host->Send(cl::view::EditorSetKey{Path, Name, std::string(TCHAR_TO_UTF8(*Text))}); });
    case ParamKind::Set:
      return SAssignNew(Chips, SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4., 4.));
    case ParamKind::Amount: {
      constexpr float SubShare = 0.34f, SubLeast = 110.f, SubPx = 11.5f, SummaryPx = 11.5f;
      FShopBoxLook Dashed;
      Dashed.Border = Style.CLine;
      Dashed.bDashedBorder = true;
      return SNew(SVerticalBox) +
             SVerticalBox::Slot().AutoHeight()[
                 SNew(SHorizontalBox) +
                 SHorizontalBox::Slot().FillWidth(SubShare).VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[
                     SNew(SBox).MinDesiredWidth(SubLeast)[
                         SNew(STextBlock).Text(FText::FromString(TEXT("Flat"))).Font(Style.Text(SubPx)).ColorAndOpacity(Style.CInk2).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]] +
                 SHorizontalBox::Slot().FillWidth(1.f - SubShare).VAlign(VAlign_Center)[
                     SAssignNew(Number, SEditorNumber).Host(Host).HasUnit(false).OnChanged_Lambda([this](bool, float Value) {
                       Host->Send(cl::view::EditorSetNumber{Path, Name, true, Value});
                     })]] +
             SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[
                 SNew(SHorizontalBox) +
                 SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[
                     SAssignNew(ScalingToggle, SShopButton).Context(Ui).Look(EditorParts::QuietLook(*Ui, 20.f, 6.f, 11.f)).OnClicked_Lambda([this] {
                       bScalingOpen = !bScalingOpen;
                     })] +
                 SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SAssignNew(AmountSummary, SShopLabel).Font(Style.Text(SummaryPx)).ColorAndOpacity(Style.CGold)]] +
             SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 2.f)[
                 SAssignNew(PartsBox, SBox)[
                     SNew(SShopBox).Look(Dashed).Padding(FMargin(6.f, 4.f))[
                         SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[SAssignNew(PartRows, SVerticalBox)] +
                         SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[
                             SAssignNew(InertPartsToggle, SShopButton)
                                 .Context(Ui)
                                 .Look(EditorParts::QuietLook(*Ui, 18.f, 2.f, 11.5f))
                                 .Text(FText::FromString(TEXT("Not in effect here")))
                                 .OnClicked_Lambda([this] { bInertPartsOpen = !bInertPartsOpen; })] +
                         SVerticalBox::Slot().AutoHeight()[SAssignNew(InertPartRows, SVerticalBox)]]]];
    }
  }
  return SNullWidget::NullWidget;
}

void SEditorParam::Update(const cl::view::EditorParam& Param) {
  using cl::view::ParamKind;
  Label->Show(Param.label);
  Label->ShowTip(Param.doc);
  Hint.Set(Param.hint);
  InertWhy->Show(Param.inert);
  bError = Param.error;
  const bool bEnabled = !Host->bReadOnly;
  // A read-only form keeps its fields and chips readable.
  constexpr float ReadOnlyOpacity = 0.85f, InertOpacity = 0.6f;
  ControlBox->SetRenderOpacity((bInert ? InertOpacity : 1.f) * (bEnabled || SettingKind == ParamKind::Number || SettingKind == ParamKind::Amount ? 1.f : ReadOnlyOpacity));
  switch (SettingKind) {
    case ParamKind::Number:
      Number->Set(EditorParam::NumberOf(Param), bEnabled);
      Number->Flush();
      break;
    case ParamKind::Enum: {
      uint32 Shape = static_cast<uint32>(Param.options.size());
      int32 Selected = INDEX_NONE, Real = 0;
      for (int32 Index = 0; Index < static_cast<int32>(Param.options.size()); ++Index) {
        const cl::view::ParamOption& Option = Param.options[Index];
        Shape = HashCombineFast(Shape, HashCombineFast(EditorParam::HashOf(Option.value), EditorParam::HashOf(Option.label)));
        if (Option.selected) Selected = Index;
        Real += Option.enabled ? 1 : 0;
      }
      if (!bOptionsBuilt || Shape != OptionsShape) {
        bOptionsBuilt = true;
        OptionsShape = Shape;
        TArray<FText> Labels;
        OptionValues.Reset();
        for (const cl::view::ParamOption& Option : Param.options) {
          Labels.Add(CyberlaneUiText::Text(Option.label));
          OptionValues.Emplace(Option.value);
        }
        Select->SetOptions(Labels);
      }
      Select->SetSelectedIndex(Selected);
      // Fewer than two real options: there is nothing to choose.
      Select->SetEnabled(bEnabled && Real >= 2);
      break;
    }
    case ParamKind::Bool:
      Check->SetIsChecked(Param.on);
      if (!bOnSet || bShownOn != Param.on) {
        bOnSet = true;
        bShownOn = Param.on;
        Check->SetLabel(FText::FromString(Param.on ? TEXT("On") : TEXT("Off")));
      }
      Check->SetEnabled(bEnabled);
      break;
    case ParamKind::Key:
      KeyField->SetText(CyberlaneUiText::String(Param.text));
      KeyField->SetEnabled(bEnabled);
      break;
    case ParamKind::Set:
      UpdateSet(Param);
      break;
    case ParamKind::Amount:
      UpdateAmount(Param);
      break;
  }
}

void SEditorParam::UpdateSet(const cl::view::EditorParam& Param) {
  uint32 Shape = static_cast<uint32>(Param.options.size());
  for (const cl::view::ParamOption& Option : Param.options) Shape = HashCombineFast(Shape, EditorParam::HashOf(Option.value));
  if (!bOptionsBuilt || Shape != OptionsShape) {
    bOptionsBuilt = true;
    OptionsShape = Shape;
    Chips->ClearChildren();
    ChipButtons.Reset();
    OptionValues.Reset();
    ChipFlashedAt.Reset();
    const FShopButtonLook Look = EditorParts::SetChipLook(*Host->Env->Ui);
    for (const cl::view::ParamOption& Option : Param.options) {
      const int32 Index = ChipButtons.Num();
      TSharedPtr<SShopButton> Chip;
      Chips->AddSlot()[SAssignNew(Chip, SShopButton).Context(Host->Env->Ui).Look(Look).OnClicked_Lambda([this, Index] {
        // A set keeps at least one value: the only selected chip stays and flashes.
        int32 SelectedCount = 0;
        for (const TSharedPtr<SShopButton>& Other : ChipButtons) SelectedCount += Other->IsSelected() ? 1 : 0;
        if (ChipButtons[Index]->IsSelected() && SelectedCount <= 1) {
          ChipFlashedAt[Index] = EditorParts::AppSeconds();
          return;
        }
        Host->Send(cl::view::EditorSetOption{Path, Name, OptionValues[Index]});
      })];
      ChipButtons.Add(Chip);
      OptionValues.Emplace(Option.value);
      ChipFlashedAt.Add(-1.);
    }
  }
  for (int32 Index = 0; Index < ChipButtons.Num(); ++Index) {
    ChipButtons[Index]->Show(Param.options[Index].label);
    ChipButtons[Index]->SetIsSelected(Param.options[Index].selected);
    ChipButtons[Index]->SetEnabled(!Host->bReadOnly);
  }
}

void SEditorParam::RebuildParts(const cl::view::EditorParam& Param) {
  const FCyberlaneUiStyle& Style = Host->Style();
  constexpr float SubShare = 0.34f, SubLeast = 110.f, SubPx = 11.5f, WhyPx = 11.f, InertOpacity = 0.6f;
  PartRows->ClearChildren();
  InertPartRows->ClearChildren();
  PartNumbers.Reset();
  PartNames.Reset();
  bool bFolded = false;
  for (const cl::view::AmountPart& Part : Param.parts) {
    const int32 Index = PartNumbers.Num();
    const bool bPartInert = !Part.inert.empty();
    TSharedPtr<SEditorNumber> PartNumber;
    const TSharedRef<SShopLabel> PartLabel = SShopLabel::Line(Style.Text(SubPx), Style.CInk2);
    PartLabel->Show(Part.label);
    PartLabel->ShowTip(Part.inert);
    const TSharedRef<SVerticalBox> Row = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[
        SNew(SHorizontalBox) +
        SHorizontalBox::Slot().FillWidth(SubShare).VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[SNew(SBox).MinDesiredWidth(SubLeast)[PartLabel]] +
        SHorizontalBox::Slot().FillWidth(1.f - SubShare).VAlign(VAlign_Center)[
            SAssignNew(PartNumber, SEditorNumber).Host(Host).HasUnit(Part.percent).OnChanged_Lambda([this, Index](bool, float Value) {
              Host->Send(cl::view::EditorSetPart{Path, Name, PartNames[Index], Value});
            })]];
    if (bPartInert) {
      const TSharedRef<SShopLabel> Why = SShopLabel::Wrapped(Style.Text(WhyPx), Style.CInk2, 1.35f);
      Why->Show(Part.inert);
      Row->AddSlot().AutoHeight().Padding(6.f, 0.f, 0.f, 3.f)[Why];
      Row->SetRenderOpacity(InertOpacity);
    }
    // A part that does nothing here and holds nothing is folded away; one that still holds a value stays, dim.
    const bool bFold = bPartInert && Part.value == 0.f;
    bFolded |= bFold;
    SVerticalBox& Into = bFold ? *InertPartRows : *PartRows;
    Into.AddSlot().AutoHeight().Padding(0.f, Into.NumSlots() == 0 ? 0.f : 3.f, 0.f, 0.f)[Row];
    PartNumbers.Add(PartNumber);
    PartNames.Emplace(Part.part);
  }
  InertPartsToggle->SetVisibility(bFolded ? EVisibility::Visible : EVisibility::Collapsed);
}

void SEditorParam::UpdateAmount(const cl::view::EditorParam& Param) {
  const bool bEnabled = !Host->bReadOnly;
  FEditorNumberModel Flat = EditorParam::NumberOf(Param);
  Flat.bOptional = false;
  Flat.bSet = true;
  Number->Set(Flat, bEnabled);
  Number->Flush();
  AmountSummary->Show(Param.amountSummary);

  uint32 Shape = static_cast<uint32>(Param.parts.size());
  bool bAnySet = false;
  for (const cl::view::AmountPart& Part : Param.parts) {
    Shape = HashCombineFast(Shape, HashCombineFast(EditorParam::HashOf(Part.part), EditorParam::HashOf(Part.inert)));
    Shape = HashCombineFast(Shape, (Part.percent ? 1u : 0u) | (!Part.inert.empty() && Part.value == 0.f ? 2u : 0u));
    bAnySet |= Part.value != 0.f;
  }
  if (!bPartsBuilt || Shape != PartsShape) {
    bPartsBuilt = true;
    PartsShape = Shape;
    RebuildParts(Param);
  }
  // The box starts open when a part is set; from then on it is as the player left it.
  if (!bScalingDecided) {
    bScalingDecided = true;
    bScalingOpen = bAnySet;
  }
  for (int32 Index = 0; Index < PartNumbers.Num(); ++Index) {
    const cl::view::AmountPart& Part = Param.parts[Index];
    FEditorNumberModel Model;
    Model.Value = Part.value;
    Model.Min = Part.min;
    Model.Max = Part.max;
    Model.Step = Part.step;
    Model.bPercent = Part.percent;
    PartNumbers[Index]->Set(Model, bEnabled);
    PartNumbers[Index]->Flush();
  }
  ScalingToggle->SetText(FText::FromString(bScalingOpen ? TEXT("Scaling ▾") : TEXT("Scaling ▸")));
  PartsBox->SetVisibility(bScalingOpen && !Param.parts.empty() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
  InertPartRows->SetVisibility(bInertPartsOpen ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
}

void SEditorParam::TakeFocus() {
  using cl::view::ParamKind;
  switch (SettingKind) {
    case ParamKind::Number:
    case ParamKind::Amount: Number->TakeFocus(); break;
    case ParamKind::Enum: Select->TakeFocus(); break;
    case ParamKind::Bool: Check->TakeFocus(); break;
    case ParamKind::Key: KeyField->TakeFocus(); break;
    case ParamKind::Set:
      if (!ChipButtons.IsEmpty()) ChipButtons[0]->TakeFocus();
      break;
  }
}

int32 SEditorParam::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                            int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
  const FCyberlaneUiStyle& Style = Host->Style();
  const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
  if (bError) {
    // The error mark: a 1 px bad outline and a faint fill.
    const ShopPaint::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, Opacity};
    const FSlateRect Rect = ShopPaint::Whole(AllottedGeometry);
    ShopPaint::Box(Paint, Rect, FShopPalette::Get().ErrorMarkFill, Style.CBad, 1.f, 0.f);
  }
  int32 Top = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
  // The chip a click could not take away flashes gold.
  const double Now = EditorParts::AppSeconds();
  for (int32 Index = 0; Index < ChipFlashedAt.Num(); ++Index) {
    const float Progress = static_cast<float>((Now - ChipFlashedAt[Index]) / EditorParam::ChipFlashSeconds);
    if (ChipFlashedAt[Index] < 0. || Progress >= 1.f) continue;
    const FGeometry& Chip = ChipButtons[Index]->GetCachedGeometry();
    const FVector2D At = AllottedGeometry.AbsoluteToLocal(Chip.GetAbsolutePosition());
    const FVector2D Size = Chip.GetLocalSize();
    EditorParts::PaintFlash({OutDrawElements, Top + 1, AllottedGeometry, Opacity}, FSlateRect(At.X, At.Y, At.X + Size.X, At.Y + Size.Y), Style.CGold,
                            EditorParts::EaseOut(Progress));
  }
  return Top + 1;
}

void SEditorParam::OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) {
  SCompoundWidget::OnMouseEnter(Geometry, Event);
  OnHint.ExecuteIfBound(Hint.Get());
}

void SEditorParam::OnFocusChanging(const FWeakWidgetPath&, const FWidgetPath& NewWidgetPath, const FFocusEvent&) {
  if (NewWidgetPath.IsValid() && NewWidgetPath.ContainsWidget(this)) OnHint.ExecuteIfBound(Hint.Get());
}
