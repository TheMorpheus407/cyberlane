// The inspector card (Inspector.h): placement over the column the row is not in, its content, and its timing.
// Design: docs/unreal/modules/ui/shop.md, section Inspector.cpp.
// Browser reference: packages/client/src/shop/sheetInspector.ts, ui/shop.css (.sheet-inspector).
#include "Inspector.h"

#include "Framework/Application/SlateApplication.h"
#include "Styling/SlateStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/SRichTextBlock.h"

namespace Inspector {
namespace {
// The body's column ends at 53.5 % of the grid; the card keeps 10 px from that line and 8 px from the grid's edges.
constexpr float SplitShare = 0.535f;
constexpr float SplitInset = 10.f;
constexpr float OuterInset = 8.f;
constexpr float Rise = 4.f;
constexpr double HoldSeconds = 0.08;
constexpr double FadeSeconds = 0.11;
// Slate's line height is a share of the face's own (Inter: 1.21 em); the sheet's is a share of the font size.
constexpr float FaceLineHeight = 1.21f;

FString Escaped(FString Text) {
  // The rich text block reads `<` as the start of a run.
  Text.ReplaceInline(TEXT("&"), TEXT("&amp;"));
  Text.ReplaceInline(TEXT("<"), TEXT("&lt;"));
  Text.ReplaceInline(TEXT(">"), TEXT("&gt;"));
  return Text;
}
}  // namespace
}  // namespace Inspector

SShopInspector::~SShopInspector() = default;

void SShopInspector::Construct(const FArguments& InArgs) {
  Env = InArgs._Env;
  const FShopPalette& P = FShopPalette::Get();
  const FCyberlaneUiStyle& Style = Env->Style();
  FShopBoxLook Look;
  Look.Fill = P.InspectorFill;
  Look.Border = P.RimHi;
  Look.Shadow = &P.InspectorShadow;
  Look.Glow = &P.InspectorGlow;
  Look.Round(4.f);

  const float CounterPx = Env->Vw(10.f, 0.68f, 11.5f);
  CounterplayStyle = MakeUnique<FTextBlockStyle>();
  CounterplayStyle->SetFont(Style.Text(CounterPx)).SetColorAndOpacity(P.Counterplay);
  Runs = MakeUnique<FSlateStyleSet>(TEXT("CyberlaneShopInspector"));
  Runs->Set(TEXT("lead"), FTextBlockStyle(*CounterplayStyle).SetFont(Style.Text(CounterPx, 700)).SetColorAndOpacity(Style.CGold));

  constexpr float SummaryLineHeight = 1.32f, CounterLineHeight = 1.28f;
  ChildSlot[SAssignNew(Card, SShopBox).Look(Look).Padding(FMargin(12.f, 9.f)).Visibility(EVisibility::Collapsed)[
      SNew(SVerticalBox) +
      SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[
          SNew(SHorizontalBox) +
          SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 8.f, 0.f)[
              SAssignNew(Title, SShopLabel).Font(Style.Text(Env->Vw(11.5f, 0.8f, 13.5f), 750)).ColorAndOpacity(Style.CInk).AutoWrapText(true)] +
          SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[
              SAssignNew(Badge, SShopLabel).Font(Style.Text(Env->Vw(9.5f, 0.65f, 11.f), 700)).ColorAndOpacity(Style.CGold)]] +
      SVerticalBox::Slot().AutoHeight()[
          SAssignNew(Summary, SShopLabel)
              .Font(Style.Text(Env->Vw(10.5f, 0.72f, 12.f)))
              .ColorAndOpacity(Style.CInk)
              .AutoWrapText(true)
              .LineHeightPercentage(SummaryLineHeight / Inspector::FaceLineHeight)] +
      SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[
          SAssignNew(Counterplay, SRichTextBlock)
              .TextStyle(CounterplayStyle.Get())
              .DecoratorStyleSet(Runs.Get())
              .AutoWrapText(true)
              .LineHeightPercentage(CounterLineHeight / Inspector::FaceLineHeight)]]];
  // The card never takes the pointer.
  SetVisibility(EVisibility::HitTestInvisible);
}

void SShopInspector::Update(const cl::view::Inspector* Model, int32 Panel) {
  const double Now = FSlateApplication::Get().GetCurrentTime();
  const float Delta = static_cast<float>(FMath::Clamp(Now - LastStep, 0., 1.));
  LastStep = Now;
  if (Model) {
    // A row inspected within the hold replaces the content without a blink.
    Title->Show(Model->title);
    Badge->Show(Model->badge);
    Summary->Show(Model->summary);
    if (KeptCounterplay.Set(Model->counterplay)) {
      // No bare lead: the line is absent while there is no counterplay (a fault of the browser that is not copied).
      Counterplay->SetText(FText::FromString(TEXT("<lead>Counterplay: </>") + Inspector::Escaped(KeptCounterplay.Get().ToString())));
      Counterplay->SetVisibility(Model->counterplay.empty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
    }
    bOverRight = Panel == 0;
    bWanted = true;
  } else if (bWanted && Now - Env->InspectLeftAt >= Inspector::HoldSeconds) {
    bWanted = false;
  }
  const float Step = Delta / static_cast<float>(Inspector::FadeSeconds);
  Shown = FMath::Clamp(Shown + (bWanted ? Step : -Step), 0.f, 1.f);
  Card->SetVisibility(Shown > 0.f ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
  const float Eased = Env->Style().Ease(Shown);
  Card->SetRenderOpacity(Eased);
  // It rises 4 px while it comes; it goes where it stands.
  Card->SetRenderTransform(FSlateRenderTransform(FVector2D(0., bWanted ? Inspector::Rise * (1.f - Eased) : 0.)));
}

void SShopInspector::HideNow() {
  bWanted = false;
  Shown = 0.f;
  Card->SetVisibility(EVisibility::Collapsed);
}

void SShopInspector::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const {
  if (!ArrangedChildren.Accepts(Card->GetVisibility())) return;
  // Over the right column for a row of the body, over the body's column for a row of Programs or passives; the
  // bottom edge 8 px above the grid's, the height by the content.
  const FVector2D Grid = AllottedGeometry.GetLocalSize();
  const float Split = Grid.X * Inspector::SplitShare;
  const float Left = bOverRight ? Split + Inspector::SplitInset : Inspector::OuterInset;
  const float Right = bOverRight ? Grid.X - Inspector::OuterInset : Split - Inspector::SplitInset;
  const float Width = FMath::Max(0.f, Right - Left);
  // The card's height follows its wrapped texts, which the engine lays out for the width of the frame before: the
  // first frame of a new text can be a line off, under the fade's first tenth of a second.
  const float Height = FMath::Min(static_cast<float>(Card->GetDesiredSize().Y), static_cast<float>(Grid.Y) - 2.f * Inspector::OuterInset);
  ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Card.ToSharedRef(), FVector2D(Left, Grid.Y - Inspector::OuterInset - Height), FVector2D(Width, Height)));
}
