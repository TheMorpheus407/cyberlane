// The HUD's transient layout: see TransientLayout.h. Design: docs/unreal/modules/ui/hud.md, "TransientLayout.cpp".
// Browser reference: game/hud/transientLayoutModel.ts (which items show), transientLayoutView.ts (the boxes),
// noticeClearance.ts, ui/hud-transients.css (the stacks' places), game/hud.ts:194-201 (the surface).
#include "TransientLayout.h"

#include "CyberlaneUiContext.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace TransientLayout {
using EItem = ECyberlaneTransient;
using EPanel = ECyberlaneFixedPanel;
using ESurface = ECyberlaneTransientSurface;

constexpr int32 Index(EItem Item) {
  return static_cast<int32>(Item);
}
constexpr int32 ItemCount = Index(EItem::Count);
/** A label keeps this far under the header (noticeClearance.ts). */
constexpr float HeaderClearance = 6.f;
/** The feed's top below the HUD's edge, in HUD units; the side stacks' share of the width and their cap in px. */
constexpr float FeedTopUnits = 45.f;
constexpr float SideWidthVw = 24.f;
constexpr float SideWidthMax = 256.f;
/** The result stack's width: this share of the viewport's width less the edge on both sides. */
constexpr float ResultWidthVw = 30.f;

enum class EStack { Upper, Lower, Feed, Side, Result };

EStack StackFor(EItem Item, ESurface Surface) {
  if (Item <= EItem::UpperCues) return EStack::Upper;
  if (Item == EItem::KillFeed) return EStack::Feed;
  if (Item == EItem::LeftCues || Item == EItem::RightCues) return EStack::Side;
  if (Item == EItem::Captions && Surface == ESurface::Result) return EStack::Result;
  return EStack::Lower;
}

/** A band: the items First to Last of the enum, in their order of precedence. */
struct FBand {
  EItem First;
  EItem Last;
  /** The feedback band shows every item that has something, side by side; any other band its first. */
  bool bAll = false;
};

constexpr FBand Bands[] = {{EItem::Threats, EItem::Threats},         {EItem::Banner, EItem::Relay},     {EItem::UpperCues, EItem::UpperCues},
                           {EItem::FirstCast, EItem::FollowLane},    {EItem::Toast, EItem::LowerCues, true}, {EItem::Captions, EItem::Captions},
                           {EItem::ProgramTip, EItem::ProgramTip},   {EItem::KillFeed, EItem::KillFeed}, {EItem::LeftCues, EItem::LeftCues},
                           {EItem::RightCues, EItem::RightCues}};

bool HasArea(const FSlateRect& Rect) {
  return Rect.Left < Rect.Right && Rect.Top < Rect.Bottom;
}

ESurface FrameSurface(const FCyberlaneUiContext& Context) {
  const cl::view::Frame& Frame = *Context.Frame;
  if (Frame.result.shown) return ESurface::Result;
  if (Frame.shop.open || Frame.hud.scoreboard.shown || Context.Open.bMenu || Context.Open.bHelp) return ESurface::Modal;
  return ESurface::Match;
}
}  // namespace TransientLayout

FCyberlaneTransientLayout& FCyberlaneTransientLayout::Of(const FCyberlaneUiContext& Context) {
  if (!Context.Transients) Context.Transients = MakeShared<FCyberlaneTransientLayout>();
  return *Context.Transients;
}

void FCyberlaneTransientLayout::Choose(ECyberlaneTransientSurface SurfaceKind, TConstArrayView<bool> HasContent, TArrayView<bool> OutShown) {
  using namespace TransientLayout;
  check(HasContent.Num() == ItemCount && OutShown.Num() == ItemCount);
  for (bool& Shown : OutShown) Shown = false;
  if (SurfaceKind == ESurface::Modal) return;
  if (SurfaceKind == ESurface::Result) {
    OutShown[Index(EItem::Captions)] = HasContent[Index(EItem::Captions)];
    return;
  }
  for (const FBand& Band : Bands) {
    for (int32 I = Index(Band.First); I <= Index(Band.Last); ++I) {
      if (!HasContent[I]) continue;
      // The tip waits behind captions and the first-cast guide.
      const bool bHeldBack = I == Index(EItem::ProgramTip) && (OutShown[Index(EItem::Captions)] || OutShown[Index(EItem::FirstCast)]);
      OutShown[I] = !bHeldBack;
      if (!Band.bAll) break;
    }
  }
}

float FCyberlaneTransientLayout::MaxWidth(const FCyberlaneUiContext& Context, ECyberlaneTransient Item) const {
  using namespace TransientLayout;
  const FCyberlaneUiScale& Scale = Context.Scale;
  const FCyberlaneUiStyle& Style = *Context.Style;
  const float FeedWidth = FMath::Min(Scale.Vw(Style.TransientFeedWidthVw), Style.TransientFeedWidthMax);
  switch (StackFor(Item, CurrentSurface)) {
    case EStack::Upper: return FMath::Max(0.f, Scale.Vw(100.f) - 2.f * (Scale.Edge + FeedWidth + Style.TransientGap));
    case EStack::Feed: return FeedWidth;
    case EStack::Side: return FMath::Min(Scale.Vw(SideWidthVw), SideWidthMax);
    case EStack::Result: return FMath::Max(0.f, Scale.Vw(ResultWidthVw) - 2.f * Scale.Edge);
    case EStack::Lower: break;
  }
  // The lower stack belongs to the action bar: as wide as the bar.
  const FSlateRect& Bar = Fixed[static_cast<int32>(EPanel::ActionBar)];
  return FMath::Max(0.f, Bar.Right - Bar.Left);
}

void FCyberlaneTransientLayout::Arrange(const FCyberlaneUiContext& Context) {
  using namespace TransientLayout;
  ArrangedAt = Context.Frame->now;
  CurrentSurface = FrameSurface(Context);
  bool Content[ItemCount], Shown[ItemCount];
  for (int32 I = 0; I < ItemCount; ++I) {
    Content[I] = Items[I].bHasContent;
    // An item whose screen is no longer up says nothing in the new round and is gone with it.
    Items[I].bHasContent = false;
    Items[I].bReported = false;
    Items[I].Place = {};
  }
  Choose(CurrentSurface, Content, Shown);
  UpperStack = FSlateRect(0.f, 0.f, 0.f, 0.f);

  const float Width = Context.Viewport.X, Height = Context.Viewport.Y;
  const float Edge = Context.Scale.Edge;
  const float Gap = Context.Style->TransientGap;
  const FSlateRect& Strip = Fixed[static_cast<int32>(EPanel::TopStrip)];
  const FSlateRect& Bar = Fixed[static_cast<int32>(EPanel::ActionBar)];
  // The upper stack follows the strip in the header's column; the lower grows upward from the bar.
  float UpperTop = (HasArea(Strip) ? Strip.Bottom : Edge) + Gap;
  float LowerBottom = Bar.Top - Gap;
  for (const FBand& Band : Bands) {
    // A band is one row; the feedback band wraps into a second when its two items do not fit side by side.
    struct FLine {
      int32 Children[2];
      int32 Count = 0;
      float Width = 0.f;
      float Height = 0.f;
    };
    FLine Lines[2];
    int32 LastLine = 0;
    const float Limit = MaxWidth(Context, Band.First);
    for (int32 I = Index(Band.First); I <= Index(Band.Last); ++I) {
      if (!Shown[I]) continue;
      const float W = FMath::Clamp<float>(Items[I].DesiredSize.X, 0.f, Limit);
      if (Lines[LastLine].Count && Lines[LastLine].Width + Gap + W > Limit) ++LastLine;
      FLine& Line = Lines[LastLine];
      Line.Width += (Line.Count ? Gap : 0.f) + W;
      Line.Height = FMath::Max<float>(Line.Height, Items[I].DesiredSize.Y);
      Line.Children[Line.Count++] = I;
    }
    if (!Lines[0].Count) continue;
    const EStack Stack = StackFor(Band.First, CurrentSurface);
    if (Stack == EStack::Lower && !HasArea(Bar)) continue;

    // The lines of a band read top down; the lower stack is filled from the bar upward, so its last line goes first.
    for (int32 Row = Stack == EStack::Lower ? LastLine : 0; Row >= 0 && Row <= LastLine; Row += Stack == EStack::Lower ? -1 : 1) {
      const FLine& Line = Lines[Row];
      float Left = (Width - Line.Width) * 0.5f;
      float Top = UpperTop;
      switch (Stack) {
        case EStack::Result:
          Left = Edge + (Limit - Line.Width) * 0.5f;
          Top = Height - Edge - Line.Height;
          break;
        case EStack::Lower:
          Left = (Bar.Left + Bar.Right - Line.Width) * 0.5f;
          Top = LowerBottom - Line.Height;
          LowerBottom = Top - Gap;
          break;
        case EStack::Upper:
          if (!HasArea(UpperStack)) UpperStack = FSlateRect(Left, Top, Left + Line.Width, Top);
          UpperStack.Left = FMath::Min(UpperStack.Left, Left);
          UpperStack.Right = FMath::Max(UpperStack.Right, Left + Line.Width);
          UpperStack.Bottom = Top + Line.Height;
          UpperTop = UpperStack.Bottom + Gap;
          break;
        case EStack::Feed:
          Left = Width - Edge - Line.Width;
          Top = Edge + FeedTopUnits * Context.Scale.Unit;
          break;
        case EStack::Side:
          Left = Band.First == EItem::LeftCues ? Context.Style->S4 : Width - Context.Style->S4 - Line.Width;
          Top = (Height - Line.Height) * 0.5f;
          break;
      }
      for (int32 J = 0; J < Line.Count; ++J) {
        FItem& Item = Items[Line.Children[J]];
        const float W = FMath::Clamp<float>(Item.DesiredSize.X, 0.f, Limit);
        const float H = FMath::Max<float>(0.f, Item.DesiredSize.Y);
        const float X = Item.CentreX >= 0.f ? Item.CentreX - W * 0.5f : Left;
        const float Y = Top + (Line.Height - H) * 0.5f;
        Item.Place = {true, FSlateRect(X, Y, X + W, Y + H)};
        Left += W + Gap;
      }
    }
  }
}

FCyberlaneTransientBox FCyberlaneTransientLayout::Report(const FCyberlaneUiContext& Context, ECyberlaneTransient Item, bool bHasContent, FVector2D DesiredSize,
                                                         float CentreX) {
  if (!Context.Frame) return {};
  FItem& Entry = Items[TransientLayout::Index(Item)];
  // A new round: the clock moved, or this item speaks a second time (the clock stands on the result screen).
  if (ArrangedAt != Context.Frame->now || Entry.bReported) Arrange(Context);
  Entry.bHasContent = bHasContent;
  Entry.bReported = true;
  Entry.DesiredSize = DesiredSize;
  Entry.CentreX = CentreX;
  return Entry.Place;
}

void FCyberlaneTransientLayout::ReportFixed(ECyberlaneFixedPanel Panel, const FSlateRect& Box) {
  Fixed[static_cast<int32>(Panel)] = Box;
}

ECyberlaneTransientSurface FCyberlaneTransientLayout::Surface() const {
  return CurrentSurface;
}

TArray<FSlateRect> FCyberlaneTransientLayout::FixedBounds() const {
  TArray<FSlateRect> Boxes;
  for (const FSlateRect& Box : Fixed)
    if (TransientLayout::HasArea(Box)) Boxes.Add(Box);
  if (TransientLayout::HasArea(UpperStack)) Boxes.Add(UpperStack);
  return Boxes;
}

bool FCyberlaneTransientLayout::HeaderBounds(FSlateRect& Out) const {
  const FSlateRect& Strip = Fixed[static_cast<int32>(ECyberlaneFixedPanel::TopStrip)];
  if (!TransientLayout::HasArea(Strip)) return false;
  Out = Strip;
  if (TransientLayout::HasArea(UpperStack)) {
    Out.Left = FMath::Min(Out.Left, UpperStack.Left);
    Out.Right = FMath::Max(Out.Right, UpperStack.Right);
    Out.Bottom = FMath::Max(Out.Bottom, UpperStack.Bottom);
  }
  return true;
}

float FCyberlaneTransientLayout::ClearHeader(float X, float Y, float HalfWidth, float Height) const {
  FSlateRect Header;
  if (Y < 0.f || !HeaderBounds(Header) || X + HalfWidth < Header.Left || X - HalfWidth > Header.Right) return Y;
  return FMath::Max(Y, Header.Bottom + Height + TransientLayout::HeaderClearance);
}

TArray<FSlateRect> FCyberlaneTransientLayout::OccupiedBounds() const {
  TArray<FSlateRect> Boxes;
  for (int32 I = 0; I < TransientLayout::ItemCount; ++I)
    if (I != TransientLayout::Index(ECyberlaneTransient::FollowLane) && Items[I].Place.bShown) Boxes.Add(Items[I].Place.Box);
  return Boxes;
}

bool FCyberlaneTransientLayout::ClearOf(const FSlateRect& Box, TConstArrayView<FSlateRect> Boxes) {
  for (const FSlateRect& B : Boxes)
    if (!(B.Right <= Box.Left || B.Left >= Box.Right || B.Bottom <= Box.Top || B.Top >= Box.Bottom)) return false;
  return true;
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneTransientLayoutTest, "Cyberlane.UI.TransientLayout",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// The cases of packages/client/test/transientLayout.test.ts, and the boxes of the stacks at 1920 x 1080.
bool FCyberlaneTransientLayoutTest::RunTest(const FString& Parameters) {
  using namespace TransientLayout;
  auto Check = [this](const TCHAR* What, ESurface Surface, std::initializer_list<EItem> Available, std::initializer_list<EItem> Expected) {
    bool Content[ItemCount] = {}, Visible[ItemCount], Wanted[ItemCount] = {};
    for (EItem Item : Available) Content[Index(Item)] = true;
    for (EItem Item : Expected) Wanted[Index(Item)] = true;
    FCyberlaneTransientLayout::Choose(Surface, Content, Visible);
    for (int32 I = 0; I < ItemCount; ++I) TestEqual(FString::Printf(TEXT("%s, item %d"), What, I), Visible[I], Wanted[I]);
  };
  Check(TEXT("slots stack from the permanent HUD toward the field"), ESurface::Match,
        {EItem::KillFeed, EItem::Captions, EItem::Relay, EItem::Toast, EItem::UpperCues, EItem::LowerCues, EItem::FirstProgram, EItem::Threats, EItem::Move,
         EItem::Banner},
        {EItem::Threats, EItem::Banner, EItem::UpperCues, EItem::Move, EItem::Toast, EItem::LowerCues, EItem::Captions, EItem::KillFeed});
  Check(TEXT("instructions yield to the current action"), ESurface::Match,
        {EItem::FirstCast, EItem::Move, EItem::FirstProgram, EItem::FollowLane, EItem::ProgramTip}, {EItem::FirstCast});
  Check(TEXT("details wait behind captions"), ESurface::Match, {EItem::Move, EItem::FirstProgram, EItem::FollowLane, EItem::ProgramTip, EItem::Captions},
        {EItem::Move, EItem::Captions});
  Check(TEXT("first Program with the tip"), ESurface::Match, {EItem::FirstProgram, EItem::FollowLane, EItem::ProgramTip},
        {EItem::FirstProgram, EItem::ProgramTip});
  Check(TEXT("follow line, relay and tip"), ESurface::Match, {EItem::FollowLane, EItem::Relay, EItem::ProgramTip},
        {EItem::Relay, EItem::FollowLane, EItem::ProgramTip});
  const std::initializer_list<EItem> Active = {EItem::Captions, EItem::Move, EItem::Threats, EItem::Toast, EItem::KillFeed, EItem::Banner, EItem::LeftCues};
  Check(TEXT("modal surfaces suppress match text"), ESurface::Modal, Active, {});
  Check(TEXT("the result retains active speech"), ESurface::Result, Active, {EItem::Captions});
  Check(TEXT("the result without speech"), ESurface::Result, {EItem::Banner, EItem::RightCues}, {});
  Check(TEXT("captions beside side cues"), ESurface::Match, {EItem::Captions, EItem::RightCues}, {EItem::Captions, EItem::RightCues});

  const FSlateRect Taken[] = {FSlateRect(100.f, 100.f, 200.f, 140.f)};
  TestTrue(TEXT("below, touching"), FCyberlaneTransientLayout::ClearOf(FSlateRect(120.f, 140.f, 160.f, 160.f), Taken));
  TestTrue(TEXT("right, touching"), FCyberlaneTransientLayout::ClearOf(FSlateRect(200.f, 110.f, 230.f, 125.f), Taken));
  TestFalse(TEXT("overlapping by two"), FCyberlaneTransientLayout::ClearOf(FSlateRect(140.f, 138.f, 180.f, 160.f), Taken));
  TestFalse(TEXT("covering"), FCyberlaneTransientLayout::ClearOf(FSlateRect(80.f, 80.f, 220.f, 160.f), Taken));

  // The stacks' places at the reference size: the feed, and the lower stack over a reported bar.
  cl::view::Frame Frame;
  const FCyberlaneUiContext Context = FCyberlaneUiContext::ForPicture(Frame, FVector2D(1920, 1080));
  FCyberlaneTransientLayout& Layout = FCyberlaneTransientLayout::Of(Context);
  const float FeedWidth = Layout.MaxWidth(Context, EItem::KillFeed);
  TestEqual(TEXT("feed width"), FeedWidth, 310.f);
  TestEqual(TEXT("upper stack width"), Layout.MaxWidth(Context, EItem::Banner), 1248.f);
  const FSlateRect Bar(553.1f, 956.4f, 1366.9f, 1060.f);
  Layout.ReportFixed(ECyberlaneFixedPanel::ActionBar, Bar);
  Layout.Report(Context, EItem::KillFeed, true, FVector2D(200.0, 30.0));
  Layout.Report(Context, EItem::Toast, true, FVector2D(300.0, 29.0));
  Layout.Report(Context, EItem::Move, true, FVector2D(200.0, 32.0));
  // The second word of an item starts the next round, in which all three stand.
  const FCyberlaneTransientBox Feed = Layout.Report(Context, EItem::KillFeed, true, FVector2D(200.0, 30.0));
  TestTrue(TEXT("feed shown in the second round"), Feed.bShown);
  TestEqual(TEXT("feed top"), Feed.Box.Top, 83.f);
  TestEqual(TEXT("feed right"), Feed.Box.Right, 1900.f);
  const FCyberlaneTransientBox Move = Layout.Report(Context, EItem::Move, true, FVector2D(200.0, 32.0));
  const FCyberlaneTransientBox Toast = Layout.Report(Context, EItem::Toast, true, FVector2D(300.0, 29.0));
  TestEqual(TEXT("instruction band sits 6 above the bar"), Move.Box.Bottom, Bar.Top - 6.f);
  TestEqual(TEXT("feedback band sits 6 above the instruction"), Toast.Box.Bottom, Move.Box.Top - 6.f);
  TestEqual(TEXT("toast centred over the bar"), (Toast.Box.Left + Toast.Box.Right) * 0.5f, (Bar.Left + Bar.Right) * 0.5f, 0.01f);
  return true;
}
#endif
