// A line of buttons from a row's choices: the action line of an open Program, the foot of an open effect, a
// `+ scaling (N)` link, and the passives' `+ add passive (N)`.
// Design: docs/unreal/modules/ui/shop.md, section RowActions.cpp.
// Browser reference: packages/client/src/shop/sheetRows.ts, sheetEffectRows.ts, ui/shop-drawers.css (.drawer-actions,
// .effect-actions, .param-scaling-link, .passive-add-btn).
#include "Rows.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"

namespace RowActions {
namespace {
using ELook = cl::view::RowChoice::Look;

// The four forms of the line; which one a row is does not change for its key.
enum class EForm : uint8 { ProgramLine, EffectFoot, ScalingLink, AddPassive };

EForm FormOf(const cl::view::ShopRow& Row) {
  if (Row.depth == 0) return EForm::AddPassive;
  if (Row.choices.size() != 1) return EForm::ProgramLine;
  return Row.choices[0].look == ELook::SubtleLink ? EForm::ScalingLink : Row.choices[0].look == ELook::Button ? EForm::EffectFoot : EForm::ProgramLine;
}
}  // namespace

class SRow final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SRow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv, EForm InForm) {
    Form = InForm;
    FShopRowOptions Options;
    Options.bHover = false;
    Options.BottomLine = FLinearColor::Transparent;
    switch (Form) {
      case EForm::ProgramLine: Options.Padding = FMargin(2.f, 6.f, 2.f, 1.f); break;  // 3 px above, then padding 3 px 2 px 1 px
      case EForm::EffectFoot: Options.Padding = FMargin(0.f, 3.f, 0.f, 0.f); break;
      case EForm::ScalingLink: Options.Padding = FMargin(0.f); break;
      case EForm::AddPassive: Options.Padding = FMargin(0.f, 4.f, 0.f, 0.f); break;
    }
    BeginRow(*InEnv, Options);
    ConstructRow(SAssignNew(Line, SHorizontalBox));
  }

private:
  FShopButtonLook LookOf(const cl::view::RowChoice& Choice) const {
    const FCyberlaneUiContext& Ui = *Env().Ui;
    if (Form == EForm::AddPassive) {
      // A full-width button over a soft top line.
      FShopButtonLook Look = ShopParts::TextLinkLook(Ui, false, 22.f, 6.f, Env().Vw(10.5f, 0.72f, 12.f));
      Look.Align = HAlign_Left;
      return Look;
    }
    if (Form == EForm::ScalingLink) return ShopParts::TextLinkLook(Ui, true, 18.f, 4.f, Env().Vw(9.5f, 0.64f, 10.5f));
    if (Choice.look == ELook::Button) return ShopParts::BoxedActionLook(Ui, Choice.positive);
    return ShopParts::TextLinkLook(Ui, Choice.look == ELook::SubtleLink, 20.f, 5.f, Env().Vw(10.f, 0.7f, 11.5f));
  }

  // The buttons are made again when the choices are others (their ids, looks or colours); else only their words follow.
  void Rebuild(const cl::view::ShopRow& Row) {
    constexpr float ButtonGap = 6.f;
    Line->ClearChildren();
    Buttons.Reset();
    Ids.Reset();
    bool bPushed = false;
    for (const cl::view::RowChoice& Choice : Row.choices) {
      // The boxed actions stand at the right end of the line; so does the single action of an effect's foot.
      if (!bPushed && Form != EForm::AddPassive && Choice.look == ELook::Button) {
        Line->AddSlot().FillWidth(1.f)[SNew(SSpacer)];
        bPushed = true;
      }
      const int32 Index = Buttons.Num();
      TSharedPtr<SShopButton> Button;
      SAssignNew(Button, SShopButton).Context(Env().Ui).Look(LookOf(Choice)).OnClicked_Lambda([this, Index] { SendChoice(Ids[Index]); });
      if (Form == EForm::AddPassive) {
        Line->AddSlot().FillWidth(1.f)[Button.ToSharedRef()];
      } else {
        Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Index == 0 ? 0.f : ButtonGap, 0.f, 0.f, 0.f)[Button.ToSharedRef()];
      }
      Buttons.Add(Button);
      Ids.Emplace(Choice.id);
    }
  }

  virtual void Show(const cl::view::ShopRow& Row) override {
    uint32 Shape = static_cast<uint32>(Row.choices.size());
    for (const cl::view::RowChoice& Choice : Row.choices) {
      Shape = HashCombineFast(Shape, FCrc::MemCrc32(Choice.id.data(), static_cast<int32>(Choice.id.size())));
      Shape = HashCombineFast(Shape, static_cast<uint32>(Choice.look) * 2u + (Choice.positive ? 1u : 0u));
    }
    if (!bBuilt || Shape != Built) {
      bBuilt = true;
      Built = Shape;
      Rebuild(Row);
    }
    for (int32 Index = 0; Index < Buttons.Num(); ++Index) {
      const cl::view::RowChoice& Choice = Row.choices[Index];
      Buttons[Index]->Show(Choice.label);
      Buttons[Index]->ShowTip(Choice.tip);
      Buttons[Index]->SetEnabled(Choice.enabled);
    }
  }
  virtual void OnMinusKey() override {}

  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override {
    // The passives' add button stands under a soft line, 4 px below the last passive.
    if (Form == EForm::AddPassive) {
      constexpr float Above = 4.f;
      ShopPaint::HLine({OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A}, 0.f, Above, AllottedGeometry.GetLocalSize().X,
                       FShopPalette::Get().LineSoft);
    }
    return SShopRow::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
  }

  EForm Form = EForm::ProgramLine;
  TSharedPtr<SHorizontalBox> Line;
  TArray<TSharedPtr<SShopButton>> Buttons;
  TArray<std::string> Ids;
  uint32 Built = 0;
  bool bBuilt = false;
};
}  // namespace RowActions

TSharedRef<SShopRow> ShopRows::MakeActions(FShopEnv& Env, const cl::view::ShopRow& Row) {
  return SNew(RowActions::SRow, &Env, RowActions::FormOf(Row));
}
