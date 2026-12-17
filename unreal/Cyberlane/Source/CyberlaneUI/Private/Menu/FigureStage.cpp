// The featured figure beside the grid: its stage painting, and over the painting's foot the kicker, the name, the
// figure's line and the voice button.
// Design: docs/unreal/modules/ui/menus.md, section FigureStage.cpp. Browser reference: menu/operative.ts:40-47,
// menu/stageArt.ts, ui/menu-room.css:50-61.
//
// The live figure (the setting `stage3d`) is not drawn here: nothing in the engine shows a figure behind the menu
// yet, so the painting stays whatever the setting says (a transparent scene would show the bare deck).
#include "MenuParts.h"
#include "MenuPieces.h"

#include "Common/STooltip.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

#include <string>

namespace FigureStage {

constexpr float MinHeightMin = 330.f, MinHeightVh = 59.f, MinHeightMax = 645.f;
constexpr float Border = 1.f;
constexpr float PaintingFromLeft = 0.14f;
constexpr float CopyTop = 23.f;
constexpr float CopyDeepAt = 0.03f, CopyMidAt = 0.52f;
constexpr float NameMin = 24.f, NameVw = 3.f, NameMax = 55.f, NameTracking = -0.055f;


int32 PaintGround(const CyberlaneUiBrushes::FPaint& Paint) {
  const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
  CyberlaneUiBrushes::Gradient(Paint, Style.TerminalMetal);
  return CyberlaneUiBrushes::Outline({Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity}, Border, Style.AlloyEdge);
}

int32 PaintCopyPlate(const CyberlaneUiBrushes::FPaint& Paint) {
  const CyberlaneMenu::FInks& Inks = CyberlaneMenu::FInks::Get();
  return CyberlaneUiBrushes::Gradient(
      Paint, CyberlaneMenu::Ramp(0.f, {{CopyDeepAt, Inks.StageCopyDeep}, {CopyMidAt, Inks.StageCopyMid}, {1.f, Inks.StageCopyMid.CopyWithNewOpacity(0.f)}}));
}

class SFigureStage final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SFigureStage) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext, CyberlaneMenu::EPicker InWhich) {
    Context = &InContext;
    Which = InWhich;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    Kicker = CyberlaneMenu::Kicker(InContext);
    Name.Block = CyberlaneMenu::Display(InContext, NameMax, NameTracking, Style.CInk);
    Line.Block = CyberlaneMenu::Note(InContext);

    ChildSlot[
      SAssignNew(Height, SBox)[
        SNew(CyberlaneMenu::SCyberlaneMenuBox).Paint(&PaintGround).Padding(FMargin(Border)).ClipContent(true)[
          SNew(SOverlay)
          + SOverlay::Slot()[SAssignNew(Scene, CyberlaneMenu::SCyberlaneMenuPicture).Anchor(FVector2D(PaintingFromLeft, 0.5))]
          + SOverlay::Slot().VAlign(VAlign_Bottom)[
            SAssignNew(Copy, CyberlaneMenu::SCyberlaneMenuBox).Paint(&PaintCopyPlate).Padding(FMargin(Style.S3, CopyTop, Style.S3, Style.S3))[
              SNew(SVerticalBox)
              + SVerticalBox::Slot().AutoHeight()[Kicker.ToSharedRef()]
              + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S1, 0.f, 0.f)[Name.Block.ToSharedRef()]
              + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S2, 0.f, Style.S2)[Line.Block.ToSharedRef()]
              + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[
                SAssignNew(Voice, CyberlaneMenu::SCyberlaneMenuVoiceButton).Context(&InContext).OnClicked_Lambda([this] {
                  if (!Figure.empty()) Context->Send(cl::view::VoicePreview{Figure});
                })
              ]
            ]
          ]
        ]
      ]
    ];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::FigurePicker& Model = Which == CyberlaneMenu::EPicker::Room ? Now.Frame->room.picker : Now.Frame->home.picker;
    if (Now.Viewport != SizedFor) {
      SizedFor = Now.Viewport;
      Height->SetMinDesiredHeight(FCyberlaneUiScale::Clamp(MinHeightMin, Now.Scale.Vh(MinHeightVh), MinHeightMax));
      Name.Block->SetFont(Now.Style->Display(FCyberlaneUiScale::Clamp(NameMin, Now.Scale.Vw(NameVw), NameMax), NameTracking));
    }
    if (!bShown || Figure != Model.featured) {
      Figure.assign(Model.featured);
      // The painting, or the figure's portrait where the project has no painting of it.
      Scene->SetPath(CyberlaneMenu::PicturePath(CyberlaneMenu::EPicture::Stage, Model.featured));
      Scene->SetFallbackPath(CyberlaneMenu::PicturePath(CyberlaneMenu::EPicture::Portrait, Model.featured));
    }
    const cl::view::FigureCard* Card = nullptr;
    for (const cl::view::FigureCard& Candidate : Model.figures) {
      if (Candidate.id == Model.featured) {
        Card = &Candidate;
        break;
      }
    }
    // A featured id that is no card of the list (an empty list): the painting alone.
    Copy->SetVisibility(Card ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    if (Name.Show(Card ? Card->label : cl::view::Text())) {
      CyberlaneTooltip::SetText(*Voice, Card ? FText::Format(INVTEXT("Preview {0}’s voice"), CyberlaneUiText::Text(Card->label)) : FText::GetEmpty());
    }
    Line.Show(Card ? Card->line : cl::view::Text());
    if (!bShown || Model.featuredChosen != bChosen) {
      bChosen = Model.featuredChosen;
      Kicker->SetText(CyberlaneUiText::Upper(bChosen ? INVTEXT("Selected operative") : INVTEXT("Operative preview")));
    }
    bShown = true;
  }

private:
  FCyberlaneUiContext* Context = nullptr;
  CyberlaneMenu::EPicker Which = CyberlaneMenu::EPicker::Room;
  TSharedPtr<SBox> Height;
  TSharedPtr<CyberlaneMenu::SCyberlaneMenuPicture> Scene;
  TSharedPtr<CyberlaneMenu::SCyberlaneMenuBox> Copy;
  TSharedPtr<STextBlock> Kicker;
  TSharedPtr<CyberlaneMenu::SCyberlaneMenuVoiceButton> Voice;
  CyberlaneMenu::FViewText Name, Line;
  /** The featured figure's id as shown: what the voice button sends. */
  std::string Figure;
  FVector2D SizedFor = FVector2D::ZeroVector;
  bool bShown = false, bChosen = false;
};

}  // namespace FigureStage

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeFigureStage(FCyberlaneUiContext& Context, EPicker Which) {
  return SNew(FigureStage::SFigureStage, Context, Which);
}
