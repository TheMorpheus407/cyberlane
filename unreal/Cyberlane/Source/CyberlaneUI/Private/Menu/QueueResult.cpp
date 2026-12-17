// The banner over the match's end screen saying what a queue match did to the rating.
// Design: docs/unreal/modules/ui/menus.md, section QueueResult.cpp. Browser reference: main.ts:65-69, 102-106,
// account/matchmaking.ts:105-110, style.css:12-16.
#include "CyberlaneScreenRegistry.h"
#include "CyberlaneUiContext.h"
#include "MenuPieces.h"

#include "Widgets/Layout/SBox.h"

namespace QueueResult {

constexpr int32 Layer = 50;
constexpr float TopAt = 0.17f;                       // of the viewport's height
constexpr float MaxWidth = 720.f, MaxWidthVw = 90.f;  // min(720 px, 90 vw)
constexpr float Border = 1.f, AccentBar = 3.f;
constexpr int32 Weight = 700;

/** Never outside a match view, and only for a match of the queue. While the result screen shows, the line stands
    there as a part of it (Hud/ResultScreen.cpp, its note), so the banner does not lie across the result's head. */
bool IsShown(const cl::view::Frame& Frame) {
  return (Frame.screen == cl::view::Screen::Match || Frame.screen == cl::view::Screen::Result) && !Frame.result.tierLine.empty() && !Frame.result.shown;
}

int32 PaintGround(const CyberlaneUiBrushes::FPaint& Paint) {
  const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
  CyberlaneUiBrushes::Fill(Paint, Style.CPanel);
  const CyberlaneUiBrushes::FPaint Over{Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity};
  // The accent bar lies inside the border, along the left edge.
  CyberlaneUiBrushes::FillRect(Over, FVector2D(Border, Border), FVector2D(AccentBar, Paint.Geometry.GetLocalSize().Y - 2. * Border), Style.CAccent);
  return CyberlaneUiBrushes::Outline(Over, Border, Style.CLineStrong);
}

class SQueueResult final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SQueueResult) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, const FCyberlaneUiContext& Context) {
    const FCyberlaneUiStyle& Style = *Context.Style;
    SetVisibility(EVisibility::HitTestInvisible);
    Line.Block = CyberlaneMenu::Text(Context, Style.TBody, Weight, Style.CInk);
    Line.Block->SetJustification(ETextJustify::Center);
    Line.bCollapseWhenEmpty = false;
    ChildSlot.HAlign(HAlign_Center).VAlign(VAlign_Top)[
      SAssignNew(Place, SBox)[
        SNew(CyberlaneMenu::SCyberlaneMenuBox).Paint(&PaintGround).Padding(FMargin(Border + Style.S4, Border + Style.S2))[Line.Block.ToSharedRef()]
      ]
    ];
  }

  void Update(const FCyberlaneUiContext& Now) {
    Line.Show(Now.Frame->result.tierLine);
    if (Now.Viewport != SizedFor) {
      SizedFor = Now.Viewport;
      Place->SetPadding(FMargin(0.f, TopAt * Now.Viewport.Y, 0.f, 0.f));
      // As wide as its text, at most the rule's width: the text wraps at what the box leaves it.
      const float Width = FMath::Min(MaxWidth, Now.Scale.Vw(MaxWidthVw));
      Line.Block->SetWrapTextAt(Width - 2.f * (Border + Now.Style->S4));
    }
  }

private:
  TSharedPtr<SBox> Place;
  CyberlaneMenu::FViewText Line;
  FVector2D SizedFor = FVector2D::ZeroVector;
};

}  // namespace QueueResult

CYBERLANE_REGISTER(Screen, QueueResult) {
  FCyberlaneScreenEntry Entry;
  Entry.Layer = QueueResult::Layer;
  Entry.Make = [](FCyberlaneUiContext& Context) -> TSharedRef<SWidget> { return SNew(QueueResult::SQueueResult, Context); };
  Entry.Shown = &QueueResult::IsShown;
  Entry.Update = [](SWidget& Screen, const FCyberlaneUiContext& Context) { static_cast<QueueResult::SQueueResult&>(Screen).Update(Context); };
  Registry.Add(TEXT("QueueResult"), MoveTemp(Entry));
}
