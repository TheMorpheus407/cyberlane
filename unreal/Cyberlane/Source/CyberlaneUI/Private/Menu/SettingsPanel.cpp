// The body of the Settings tile and the first block of the in-match menu: mouse capture, edge pan, the camera's pan
// speed. The main menu adds the language and the credits here. In a match the combat display toggles follow.
// Design: docs/unreal/modules/ui/menus.md, section SettingsPanel.cpp. Browser reference: menu/settingsPanel.ts
// (the graphics variant), ui/menu.css:137-140, game/hud/settingsMenu.ts, ui/hud-dialogs.css:128-138.
#include "MenuParts.h"
#include "SettingRows.h"
#include "CyberlaneWords.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace SettingsPanel {

using CyberlaneWords::Say;
using CyberlaneWords::SayIn;

// The slider's width: min(220 px, 40 vw).
constexpr float SliderWidth = 220.f, SliderWidthVw = 40.f;
/** The select of the language: room for the longest name of a language in itself. */
constexpr float LanguageWidth = 260.f;

class SSettingsPanel final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SSettingsPanel) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& Context, bool bInMatchMenu) {
    const FCyberlaneUiStyle& Style = *Context.Style;
    bInMatch = bInMatchMenu;
    Toggles.Reserve(bInMatch ? 8 : 3);
    Stack = SNew(CyberlaneMenu::SCyberlaneRowStack).Gap(Style.S2);
    if (!bInMatch) {
      // Only in the main menu: another language builds every screen anew, and none may do that during a match.
      const TSharedRef<STextBlock> Name = CyberlaneMenu::Text(Context, Style.TBody, 400, Style.CInk);
      Name->SetText(Say("Language"));
      const TSharedRef<SWidget> Select = Language.Make(Context, "language");
      Stack->Add(SAssignNew(Language.Row, SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Name]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S2, 0.f, 0.f, 0.f)[SNew(SBox).WidthOverride(LanguageWidth)[Select]]);
    }
    const auto Toggle = [&](cl::view::Text Id, const FText& Caption) {
      Stack->Add(Toggles.Emplace_GetRef().Make(Context, Id, Caption), 0.f, HAlign_Left);
    };
    Toggle("mouseCapture", Say("Capture mouse during matches"));
    Toggle("edgePan", Say("Move camera at screen edge"));
    Toggle("quickCast", Say("Quick cast (cast on key release)"));

    // The tile's text is the page's body text; the in-match menu's follows the HUD's text size (Update).
    PanName = CyberlaneMenu::Text(Context, Style.TBody, 400, Style.CInk);
    PanName->SetText(Say("Camera pan speed"));
    Pan.Readout.Block = CyberlaneMenu::Text(Context, Style.TBody, 400, Style.CInk);
    const TSharedRef<SWidget> Slider = Pan.Make(Context, "panSpeed");
    Stack->Add(SAssignNew(Pan.Row, SHorizontalBox)
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[PanName.ToSharedRef()]
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S2, 0.f, 0.f, 0.f)[SAssignNew(SliderPlace, SBox).WidthOverride(SliderWidth)[Slider]]
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S2, 0.f, 0.f, 0.f)[Pan.Readout.Block.ToSharedRef()]);

    if (bInMatch) {
      Toggle("lastHitMarker", Say("Last-hit mark on enemy Drones"));
      Toggle("damageNumbers", Say("Damage numbers"));
      Toggle("screenShake", Say("Camera impulse on heavy hits"));
      Toggle("ultimateCutIn", Say("Ultimate cut-in announcement"));
      Toggle("reducedMotion", Say("Reduce combat motion"));
    } else {
      const TSharedRef<STextBlock> Heading = CyberlaneMenu::Kicker(Context);
      Heading->SetText(SayIn("acknowledgements", "Credits"));
      Stack->Add(Heading, Style.S3);
      const auto Credit = [&](const FText& Line) {
        const TSharedRef<STextBlock> Paragraph = CyberlaneMenu::Note(Context);
        Paragraph->SetText(Line);
        Stack->Add(Paragraph);
      };
      Credit(Say("All images, 3D models, animations, music, sound effects and voices were generated with Higgsfield (higgsfield.ai)"));
      // The lines Epic Games asks for, in its own words: they stay English.
      Credit(INVTEXT("Cyberlane uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere."));
      Credit(INVTEXT("Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved."));
    }
    ChildSlot[Stack.ToSharedRef()];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::Frame& Frame = *Now.Frame;
    if (Now.Viewport != SizedFor) {
      SizedFor = Now.Viewport;
      SliderPlace->SetWidthOverride(FMath::Min(SliderWidth, Now.Scale.Vw(SliderWidthVw)));
      if (bInMatch) {
        const FSlateFontInfo Font = Now.Style->Text(Now.Scale.Text);
        PanName->SetFont(Font);
        Pan.Readout.Block->SetFont(Font);
      }
    }
    for (CyberlaneMenu::FSettingToggle& Toggle : Toggles) Toggle.Show(Frame);
    Pan.Show(Frame);
    if (!bInMatch) Language.Show(Frame);
    Stack->Settle();
  }

private:
  bool bInMatch = false;
  TSharedPtr<CyberlaneMenu::SCyberlaneRowStack> Stack;
  TArray<CyberlaneMenu::FSettingToggle> Toggles;
  CyberlaneMenu::FSettingSlider Pan;
  CyberlaneMenu::FSettingSelect Language;
  TSharedPtr<STextBlock> PanName;
  TSharedPtr<SBox> SliderPlace;
  FVector2D SizedFor = FVector2D::ZeroVector;
};

}  // namespace SettingsPanel

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeSettingsPanel(FCyberlaneUiContext& Context, bool bInMatch) {
  return SNew(SettingsPanel::SSettingsPanel, Context, bInMatch);
}
