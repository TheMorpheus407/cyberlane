// The body of the Sound tile and the "Sound" block of the in-match menu: mute, mix preset, five volumes, the
// announcer's voice with its preview, more lines, accessibility.
// Design: docs/unreal/modules/ui/menus.md, section SoundPanel.cpp. Browser reference: audio/panel.ts,
// audio/sound.css:121-182, style.css:6-10, ui/hud-dialogs.css:141.
#include "MenuParts.h"
#include "SettingRows.h"

#include "Common/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace SoundPanel {

constexpr float RowPx = 13.f;
constexpr float NameWidth = 82.f, ValueWidth = 40.f;
// A section: 4 px above it beyond the column's gap, a 1 px line, 6 px to its first row, rows 6 px apart.
constexpr float SectionAbove = 4.f, SectionLine = 1.f, SectionPadding = 6.f, SectionGap = 6.f;
constexpr float HeadingPx = 11.f, HeadingTracking = 0.08f, HeadingOpacity = 0.72f;

int32 PaintSectionLine(const CyberlaneUiBrushes::FPaint& Paint) {
  return CyberlaneUiBrushes::FillRect(Paint, FVector2D::ZeroVector, FVector2D(Paint.Geometry.GetLocalSize().X, SectionLine), CyberlaneMenu::FInks::Get().SectionLine);
}

class SSoundPanel final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SSoundPanel) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& Context, bool bInMatch) {
    const FCyberlaneUiStyle& Style = *Context.Style;
    Toggles.Reserve(6);
    Sliders.Reserve(5);
    Selects.Reserve(3);
    Stacks.Reserve(3);

    const auto Stack = [&](float Gap) { return Stacks.Add_GetRef(SNew(CyberlaneMenu::SCyberlaneRowStack).Gap(Gap)).ToSharedRef(); };
    const auto Toggle = [&](CyberlaneMenu::SCyberlaneRowStack& To, cl::view::Text Id, const FText& Caption) {
      To.Add(Toggles.Emplace_GetRef().Make(Context, Id, Caption), 0.f, HAlign_Left);
    };
    // A row of the grid 82 px, 1fr, auto with gap 8 px: the name, the control, and what stands at the right end.
    const auto Row = [&](const FText& Name, const TSharedRef<SWidget>& Control, const TSharedPtr<SWidget>& AtEnd) {
      const TSharedRef<STextBlock> NameBlock = CyberlaneMenu::Text(Context, RowPx, 400, Style.CInk2);
      NameBlock->SetText(Name);
      const TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(NameWidth)[NameBlock]]
        + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(Style.S2, 0.f, 0.f, 0.f)[Control];
      if (AtEnd) Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S2, 0.f, 0.f, 0.f)[AtEnd.ToSharedRef()];
      return Line;
    };
    const auto Select = [&](CyberlaneMenu::SCyberlaneRowStack& To, cl::view::Text Id, const FText& Name, const TSharedPtr<SWidget>& AtEnd) {
      CyberlaneMenu::FSettingSelect& Made = Selects.Emplace_GetRef();
      const TSharedRef<SWidget> Line = Row(Name, Made.Make(Context, Id), AtEnd);
      Made.Row = Line;
      To.Add(Line);
    };
    const auto Slider = [&](CyberlaneMenu::SCyberlaneRowStack& To, cl::view::Text Id, const FText& Name) {
      CyberlaneMenu::FSettingSlider& Made = Sliders.Emplace_GetRef();
      Made.Readout.Block = CyberlaneMenu::Text(Context, RowPx, 400, Style.CInk2);
      const TSharedRef<SWidget> Line = Row(Name, Made.Make(Context, Id), SNew(SBox).WidthOverride(ValueWidth).HAlign(HAlign_Right)[Made.Readout.Block.ToSharedRef()]);
      Made.Row = Line;
      To.Add(Line);
    };
    const auto Section = [&](CyberlaneMenu::SCyberlaneRowStack& To, const TSharedRef<CyberlaneMenu::SCyberlaneRowStack>& Rows) {
      To.Add(SNew(CyberlaneMenu::SCyberlaneMenuBox).Paint(&PaintSectionLine).Padding(FMargin(0.f, SectionLine + SectionPadding, 0.f, 0.f))[Rows], SectionAbove);
    };

    const TSharedRef<CyberlaneMenu::SCyberlaneRowStack> Column = Stack(Style.S2);
    Toggle(*Column, "muted", INVTEXT("Mute all sound"));
    Select(*Column, "mixPreset", INVTEXT("Mix preset"), nullptr);
    Slider(*Column, "masterVolume", INVTEXT("Master"));
    Slider(*Column, "sfxVolume", INVTEXT("Effects"));
    Slider(*Column, "announcerVolume", INVTEXT("Announcer"));
    Slider(*Column, "voiceVolume", INVTEXT("Voices"));
    Slider(*Column, "musicVolume", INVTEXT("Music"));

    const TSharedRef<CyberlaneMenu::SCyberlaneRowStack> Voice = Stack(SectionGap);
    Select(*Voice, "announcer", INVTEXT("Announcer"),
           SNew(SCyberlaneButton).Context(&Context).Variant(ECyberlaneButtonVariant::Ghost).Text(INVTEXT("Preview"))
             .OnClicked_Lambda([Ui = &Context] { Ui->Send(cl::view::AnnouncerPreview{}); }));
    Toggle(*Voice, "moreLines", INVTEXT("More lines (figures speak on every occasion, not only after a take-down)"));
    Section(*Column, Voice);

    const TSharedRef<CyberlaneMenu::SCyberlaneRowStack> Access = Stack(SectionGap);
    const TSharedRef<STextBlock> Heading = CyberlaneMenu::Text(Context, HeadingPx, 400, Style.CInk.CopyWithNewOpacity(HeadingOpacity), HeadingTracking);
    Heading->SetText(CyberlaneUiText::Upper(INVTEXT("Accessibility")));
    Access->Add(Heading);
    Toggle(*Access, "monoAudio", INVTEXT("Mono audio downmix"));
    Toggle(*Access, "subtitles", INVTEXT("Subtitles (announcer & voices)"));
    Select(*Access, "subtitleScale", INVTEXT("Text size"), nullptr);
    Toggle(*Access, "visualCues", INVTEXT("Visual threat & direction cues"));
    Section(*Column, Access);

    ChildSlot.Padding(bInMatch ? 0.f : Style.S3)[Column];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::Frame& Frame = *Now.Frame;
    for (CyberlaneMenu::FSettingToggle& Toggle : Toggles) Toggle.Show(Frame);
    for (CyberlaneMenu::FSettingSlider& Slider : Sliders) Slider.Show(Frame);
    for (CyberlaneMenu::FSettingSelect& Select : Selects) Select.Show(Frame);
    for (const TSharedPtr<CyberlaneMenu::SCyberlaneRowStack>& Stack : Stacks) Stack->Settle();
  }

private:
  TArray<CyberlaneMenu::FSettingToggle> Toggles;
  TArray<CyberlaneMenu::FSettingSlider> Sliders;
  TArray<CyberlaneMenu::FSettingSelect> Selects;
  /** The column and the two sections' rows. */
  TArray<TSharedPtr<CyberlaneMenu::SCyberlaneRowStack>> Stacks;
};

}  // namespace SoundPanel

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeSoundPanel(FCyberlaneUiContext& Context, bool bInMatch) {
  return SNew(SoundPanel::SSoundPanel, Context, bInMatch);
}
