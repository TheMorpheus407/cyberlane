// The first-match guides: move, first Program, first cast, the way to the lane. Design:
// docs/unreal/modules/ui/hud.md, section Guides.cpp. Browser reference: game/guide/*.ts and *.css,
// game/guide/laneGuidePlacement.ts. Which guide is due and its wording are the view's (Hud::guides); the ids
// emptySlot and chargeWait have no element (they are toasts and the slot's countdown).
//
// How a mark of the view is read (hud.h, GuideMark):
// - "move", "firstProgram", "firstCast": `text` is the sentence, `key` the part of it that is set apart (the accent
//   words of the move guide, the key cap of the other two). Where `text` holds `key`, the part stands in its place;
//   a key the sentence does not hold follows it as a cap.
// - "lane" with onGround: one mark of the route, the nearest first, with `pos`, `dir` and the caption as `text`.
//   "lane" without onGround: the follow line's sentence.
// One element for the four rows of the lower stack's instruction band and the lane marker on the ground.
#include "ActionBar.h"
#include "HudElement.h"
#include "TransientLayout.h"

namespace Guides {

using namespace CyberlaneHudPaint;

// moveGuide.css.
constexpr float MovePadX = 12.f, MovePadY = 4.f;
constexpr float MoveLine = 1.4f;
constexpr float MouseWide = 0.87f, MouseTall = 1.24f, MouseRound = 0.46f;   // em
constexpr float MouseStroke = 1.5f, MouseGap = 8.f, MouseButton = 0.48f;
// firstProgramGuide.css.
constexpr float ProgramPadX = 12.f, ProgramPadY = 4.f, ProgramGap = 8.f;
constexpr float ProgramLine = 1.4f, ProgramCap = 1.5f;
// firstCastGuide.css.
constexpr float CastPadX = 8.f, CastPadY = 4.f, CastGap = 4.f;
constexpr float CastSize = 14.f, CastLine = 1.35f, CastCap = 1.4f;
constexpr float PointerWide = 8.f, PointerTall = 4.f;
/** A key cap's text against the sentence's, and its side padding (components.css:127-131). */
constexpr float CapText = 0.85f, CapPad = 3.f;
// laneGuide.css, in em of the marker's font.
constexpr float LaneLine = 1.45f;
constexpr float EllipseWide = 4.5f, EllipseTall = 2.65f, EllipseStroke = 0.16f, EllipseFill = 0.56f;
constexpr float ArrowWide = 2.35f, ArrowTall = 1.2f, ArrowSecond = 0.38f;
constexpr float CaptionDrop = 1.65f, CaptionSize = 0.9f, CaptionPad = 8.f;
constexpr int32 EllipseSteps = 48;
// laneGuidePlacement.ts: where on the viewport a mark may stand, and how far it keeps from the own figure.
constexpr float FieldLeft = 0.05f, FieldRight = 0.95f, FieldTop = 0.18f, FieldBottom = 0.73f;
constexpr float FigureHalf = 0.13f, FigureReach = 0.09f, FigureBar = 2.6f;

/** One sentence with a part set apart. */
struct FSentence {
  FCyberlaneHudText Text, Key;
  FString Before, Part, After;
  float BeforeWidth = 0.f, PartWidth = 0.f, AfterWidth = 0.f;
  float MeasuredAt = 0.f;

  /** Takes the mark's texts; splits and measures anew when they or the size changed. */
  void Take(const cl::view::GuideMark* Mark, const FSlateFontInfo& Font, const FSlateFontInfo& PartFont, float Stamp, float PixelScale) {
    const bool bText = Text.Set(Mark ? Mark->text : cl::view::Text());
    const bool bKey = Key.Set(Mark ? Mark->key : cl::view::Text());
    if (!bText && !bKey && MeasuredAt == Stamp) return;
    MeasuredAt = Stamp;
    // The part stands in the sentence only as whole words of it ("Release Q to cast"); a key that is merely a letter
    // of some word ("P" in "Program") follows the sentence as a cap.
    int32 At = Key.IsEmpty() ? INDEX_NONE : (*Text).Find(*Key, ESearchCase::CaseSensitive);
    while (At != INDEX_NONE) {
      const int32 End = At + (*Key).Len();
      const bool bStarts = At == 0 || (*Text)[At - 1] == TEXT(' ');
      const bool bEnds = End == (*Text).Len() || (*Text)[End] == TEXT(' ');
      if (bStarts && bEnds) break;
      At = (*Text).Find(*Key, ESearchCase::CaseSensitive, ESearchDir::FromStart, At + 1);
    }
    Part = *Key;
    Before = At == INDEX_NONE ? *Text : (*Text).Left(At);
    After = At == INDEX_NONE ? FString() : (*Text).Mid(At + Part.Len());
    BeforeWidth = Measure(Font, Before, PixelScale).X;
    PartWidth = Measure(PartFont, Part, PixelScale).X;
    AfterWidth = Measure(Font, After, PixelScale).X;
  }
  bool IsEmpty() const { return Text.IsEmpty(); }
};

/** The width of a key cap of the given height around a label of the given width. */
float CapWidth(float Height, float LabelWidth) {
  return FMath::Max(Height, LabelWidth + (CapPad + 1.f) * 2.f);
}

void DrawCap(const FSurface& Canvas, const FSlateRect& Cap, const FString& Label, const FSlateFontInfo& Font) {
  const FCyberlaneUiStyle& Style = Canvas.Style();
  Fill(Canvas, Cap, Style.CVoid);
  Border(Canvas, Cap, Style.CAccentDim);
  Canvas.Lift();
  TextIn(Canvas, Cap, Label, FInk(Font, Style.CAccent), EAlign::Centre, false);
  Canvas.Layer -= 1;
}

struct FLaneMark {
  FVector2D Pos, Dir;
};

class SElement final : public SCyberlaneHudElement {
public:
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext) {
    SCyberlaneHudElement::Construct(InArgs, InContext);
    Shop = CyberlaneIcon::Find(ECyberlaneIconFamily::Line, FStringView(TEXT("shop")));
  }

  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const FCyberlaneUiScale& Scale = InContext.Scale;
    FCyberlaneTransientLayout& Layout = FCyberlaneTransientLayout::Of(InContext);
    TakeViewport(InContext);
    const float Pixels = PaintedScale();

    const cl::view::GuideMark* MoveMark = nullptr;
    const cl::view::GuideMark* ProgramMark = nullptr;
    const cl::view::GuideMark* CastMark = nullptr;
    const cl::view::GuideMark* FollowMark = nullptr;
    const cl::view::GuideMark* FirstLane = nullptr;
    Route.Reset();
    for (const cl::view::GuideMark& Mark : Frame.hud.guides) {
      if (Mark.id == "move") MoveMark = &Mark;
      else if (Mark.id == "firstProgram") ProgramMark = &Mark;
      else if (Mark.id == "firstCast") CastMark = &Mark;
      else if (Mark.id == "lane" && !Mark.onGround) FollowMark = &Mark;
      else if (Mark.id == "lane") {
        if (!FirstLane) FirstLane = &Mark;
        Route.Add({FVector2D(Mark.pos.x, Mark.pos.y), FVector2D(Mark.dir.x, Mark.dir.y)});
      }
    }

    // move: its ground anchor decides only whether it shows.
    MoveSize = FScale::Clamp(12.f, Scale.Vh(1.95f), 17.f);
    FVector2D Unused;
    const bool bMoveSeen = !MoveMark || !MoveMark->onGround || !InContext.Hooks.ScreenOf ||
                           (InContext.ScreenOf(MoveMark->pos.x, 0.0, MoveMark->pos.y, Unused) && Unused.X >= 0 && Unused.Y >= 0 && Unused.X <= InContext.Viewport.X &&
                            Unused.Y <= InContext.Viewport.Y);
    Move.Take(bMoveSeen ? MoveMark : nullptr, Style.Text(MoveSize, 500), Style.Text(MoveSize, 700), MoveSize * Pixels, Pixels);
    const FVector2D MoveBox(MovePadX * 2.f + 2.f + MoveSize * MouseWide + MouseGap + Move.BeforeWidth + Move.PartWidth + Move.AfterWidth,
                            MoveSize * MoveLine + MovePadY * 2.f + 2.f);
    MovePlace = Layout.Report(InContext, ECyberlaneTransient::Move, !Move.IsEmpty(), MoveBox);

    ProgramSize = FScale::Clamp(14.f, Scale.Vh(1.5f), 17.f);
    Program.Take(ProgramMark, Style.Text(ProgramSize, 650), Style.Text(ProgramSize * CapText, 800), ProgramSize * Pixels, Pixels);
    const float ProgramCapWidth = Program.Part.IsEmpty() ? 0.f : ProgramGap + CapWidth(ProgramSize * ProgramCap, Program.PartWidth);
    const FVector2D ProgramBox(ProgramPadX * 2.f + 2.f + ProgramSize + ProgramGap + Program.BeforeWidth + Program.AfterWidth + ProgramCapWidth,
                               ProgramSize * ProgramLine + ProgramPadY * 2.f + 2.f);
    ProgramPlace = Layout.Report(InContext, ECyberlaneTransient::FirstProgram, !Program.IsEmpty(), ProgramBox);

    Cast.Take(CastMark, Style.Text(CastSize, 650), Style.Text(CastSize * CapText, 800), CastSize * Pixels, Pixels);
    const float CastCapWidth = Cast.Part.IsEmpty() ? 0.f : CapWidth(CastSize * CastCap, Cast.PartWidth);
    const float CastGaps = (Cast.Before.IsEmpty() ? 0.f : CastGap) + (Cast.After.IsEmpty() || Cast.Part.IsEmpty() ? 0.f : CastGap);
    const FVector2D CastBox(CastPadX * 2.f + 2.f + Cast.BeforeWidth + CastCapWidth + Cast.AfterWidth + CastGaps, CastSize * CastLine + CastPadY * 2.f + 2.f);
    // Its centre stands over the centre of the slot being aimed.
    bool bUplink = false;
    for (const cl::view::ProgramSlot& Slot : Frame.self.programs) bUplink |= Slot.uplink;
    const float CastCentre = CastMark && CastMark->slot >= 0 ? CyberlaneActionBar::SlotCentre(InContext, bUplink, CastMark->slot % CyberlaneActionBar::Columns) : -1.f;
    CastPlace = Layout.Report(InContext, ECyberlaneTransient::FirstCast, !Cast.IsEmpty(), CastBox, CastCentre);

    // lane: the marker on the ground where a mark of the route has a clear place, else the follow line.
    LaneSize = FScale::Clamp(12.f, Scale.Vh(1.85f), 17.f);
    const FSlateFontInfo CaptionFont = Style.Text(LaneSize * CaptionSize, 700, Style.TrackLabel);
    if (Caption.Set(FirstLane ? FirstLane->text : cl::view::Text(), true) || CaptionAt != LaneSize * Pixels) {
      CaptionAt = LaneSize * Pixels;
      CaptionWidth = Measure(CaptionFont, *Caption, Pixels).X + CaptionPad * 2.f;
    }
    const FSlateFontInfo LaneFont = Style.Text(LaneSize, 700);
    Follow.Take(FollowMark, LaneFont, LaneFont, LaneSize * Pixels, Pixels);
    bMarker = false;
    if (!Route.IsEmpty() && Layout.Surface() == ECyberlaneTransientSurface::Match) {
      const cl::view::Entity* Self = Frame.find(Frame.self.entity);
      FVector2D At;
      float Angle = 0.f;
      if (Self && PlaceMarker(InContext, FVector2D(Self->pos.x, Self->pos.y), At, Angle)) {
        At = FVector2D(FMath::RoundToDouble(At.X), FMath::RoundToDouble(At.Y));
        const float CaptionTop = At.Y + CaptionDrop * LaneSize;
        const FSlateRect CaptionBox(At.X - CaptionWidth * 0.5f, CaptionTop, At.X + CaptionWidth * 0.5f, CaptionTop + LaneSize * CaptionSize * LaneLine);
        if (FCyberlaneTransientLayout::ClearOf(CaptionBox, Layout.OccupiedBounds())) {
          bMarker = true;
          MarkerAt = At;
          MarkerAngle = Angle;
        }
      }
    }
    const bool bFollow = !Route.IsEmpty() && !bMarker && !Follow.IsEmpty();
    FollowPlace = Layout.Report(InContext, ECyberlaneTransient::FollowLane, bFollow,
                                FVector2D(Follow.BeforeWidth + Follow.PartWidth + Follow.AfterWidth + CaptionPad * 2.f, LaneSize * LaneLine));
  }

private:
  using FScale = FCyberlaneUiScale;

  /** laneGuidePlacement.ts: the first mark of the route that is on the field and clear of the own figure. */
  bool PlaceMarker(const FCyberlaneUiContext& InContext, const FVector2D& Self, FVector2D& OutAt, float& OutAngle) const {
    const double W = InContext.Viewport.X, H = InContext.Viewport.Y;
    FVector2D Feet, Bar;
    const bool bFeet = InContext.ScreenOf(Self.X, 0.0, Self.Y, Feet);
    const bool bBar = InContext.ScreenOf(Self.X, FigureBar, Self.Y, Bar);
    for (const FLaneMark& Mark : Route) {
      FVector2D P;
      if (!InContext.ScreenOf(Mark.Pos.X, 0.0, Mark.Pos.Y, P)) continue;
      if (P.X < W * FieldLeft || P.X > W * FieldRight || P.Y < H * FieldTop || P.Y > H * FieldBottom) continue;
      // The browser's projection always gives a point; one behind the camera is as far from the mark as can be.
      const bool bClear = !bFeet || !bBar || FMath::Abs(P.X - Feet.X) > H * FigureHalf || P.Y < Bar.Y - H * FigureReach || P.Y > Feet.Y + H * FigureReach;
      if (!bClear) continue;
      FVector2D Ahead = P + FVector2D(1.0, 0.0);
      InContext.ScreenOf(Mark.Pos.X + Mark.Dir.X, 0.0, Mark.Pos.Y + Mark.Dir.Y, Ahead);
      OutAt = P;
      OutAngle = FMath::Atan2(Ahead.Y - P.Y, Ahead.X - P.X);
      return true;
    }
    return false;
  }

  virtual void Draw(const FSurface& Canvas) const override {
    const int32 Base = Canvas.Layer;
    if (bMarker) DrawMarker(Canvas);
    Canvas.Layer = Base;
    if (MovePlace.bShown) DrawMove(Canvas, MovePlace.Box);
    Canvas.Layer = Base;
    if (ProgramPlace.bShown) DrawProgram(Canvas, ProgramPlace.Box);
    Canvas.Layer = Base;
    if (CastPlace.bShown) DrawCast(Canvas, CastPlace.Box);
    Canvas.Layer = Base;
    if (FollowPlace.bShown) {
      const FCyberlaneUiStyle& Style = Canvas.Style();
      Fill(Canvas, FollowPlace.Box, Style.HudSurface);
      Canvas.Lift();
      TextIn(Canvas, FollowPlace.Box, *Follow.Text, FInk(Style.Text(LaneSize, 700), Style.CInk), EAlign::Centre);
    }
    // The highest any of them reaches: frame, content, a cap's label.
    Canvas.Layer = Base + 6;
  }

  void DrawMove(const FSurface& Canvas, const FSlateRect& At) const {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    Fill(Canvas, At, Style.HudSurface);
    Border(Canvas, At, Style.HudBorder);
    Canvas.Lift();
    const float Middle = (At.Top + At.Bottom) * 0.5f;
    float X = At.Left + 1.f + MovePadX;
    // The mouse: a rounded outline whose right button (the right half of its upper part) is filled.
    {
      const float W = MoveSize * MouseWide, H = MoveSize * MouseTall, R = FMath::Min(MoveSize * MouseRound, W * 0.5f);
      const FSlateRect Mouse(X, Middle - H * 0.5f, X + W, Middle + H * 0.5f);
      TArray<FVector2D, TInlineAllocator<40>> Outline;
      auto Arc = [&](FVector2D Centre, float From) {
        for (int32 Step = 0; Step <= 8; ++Step) {
          const float Angle = (From + Step / 8.f * 0.25f) * UE_TWO_PI;
          Outline.Add(Centre + FVector2D(FMath::Sin(Angle), -FMath::Cos(Angle)) * R);
        }
      };
      const int32 RightArc = Outline.Num();
      Arc(FVector2D(Mouse.Right - R, Mouse.Top + R), 0.f);
      const int32 RightArcEnd = Outline.Num();
      Arc(FVector2D(Mouse.Right - R, Mouse.Bottom - R), 0.25f);
      Arc(FVector2D(Mouse.Left + R, Mouse.Bottom - R), 0.5f);
      Arc(FVector2D(Mouse.Left + R, Mouse.Top + R), 0.75f);
      Outline.Add(FVector2D(Outline[0]));
      const float Split = Mouse.Top + H * MouseButton;
      TArray<FVector2D, TInlineAllocator<16>> Button;
      Button.Add(FVector2D((Mouse.Left + Mouse.Right) * 0.5, Mouse.Top));
      for (int32 Index = RightArc; Index < RightArcEnd; ++Index) Button.Add(Outline[Index]);
      Button.Add(FVector2D(Mouse.Right, Split));
      Button.Add(FVector2D((Mouse.Left + Mouse.Right) * 0.5, Split));
      FMesh Mesh(Canvas);
      Mesh.Convex(Button, Style.CAccent);
      Mesh.Draw();
      Line(Canvas, Outline, Style.CAccent, MouseStroke);
      X += W + MouseGap;
    }
    const FInk Plain(Style.Text(MoveSize, 500), Style.CInk);
    Text(Canvas, FVector2D(X, Middle), Move.Before, Plain, EAlign::Start, EAlign::Centre);
    X += Move.BeforeWidth;
    Text(Canvas, FVector2D(X, Middle), Move.Part, FInk(Style.Text(MoveSize, 700), Style.CAccent), EAlign::Start, EAlign::Centre);
    X += Move.PartWidth;
    Text(Canvas, FVector2D(X, Middle), Move.After, Plain, EAlign::Start, EAlign::Centre);
  }

  void DrawProgram(const FSurface& Canvas, const FSlateRect& At) const {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    Frame(Canvas, At);
    Fill(Canvas, FSlateRect(At.Left, At.Top, At.Left + Canvas.Hair(), At.Bottom), Style.CGold);
    Canvas.Lift();
    const float Middle = (At.Top + At.Bottom) * 0.5f;
    float X = At.Left + 1.f + ProgramPadX;
    Icon(Canvas, FSlateRect(X, Middle - ProgramSize * 0.5f, X + ProgramSize, Middle + ProgramSize * 0.5f), Shop, Style.CGold);
    X += ProgramSize + ProgramGap;
    const FInk Ink(Style.Text(ProgramSize, 650), Style.CInk);
    Text(Canvas, FVector2D(X, Middle), Program.Before, Ink, EAlign::Start, EAlign::Centre);
    X += Program.BeforeWidth;
    Text(Canvas, FVector2D(X, Middle), Program.After, Ink, EAlign::Start, EAlign::Centre);
    X += Program.AfterWidth + ProgramGap;
    if (!Program.Part.IsEmpty()) {
      const float High = ProgramSize * ProgramCap;
      DrawCap(Canvas, FSlateRect(X, Middle - High * 0.5f, X + CapWidth(High, Program.PartWidth), Middle + High * 0.5f), Program.Part,
              Style.Text(ProgramSize * CapText, 800));
    }
  }

  void DrawCast(const FSurface& Canvas, const FSlateRect& At) const {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    Fill(Canvas, At, Style.HudInset);
    Border(Canvas, At, Style.CAccentDim);
    // The pointer under its bottom edge, centred: 8 wide, 4 high, pointing down at the slot.
    {
      const float Centre = (At.Left + At.Right) * 0.5f;
      const FVector2D Points[] = {{Centre - PointerWide * 0.5f, At.Bottom}, {Centre + PointerWide * 0.5f, At.Bottom}, {Centre, At.Bottom + PointerTall}};
      FMesh Mesh(Canvas);
      Mesh.Convex(Points, Style.CAccent);
      Mesh.Draw();
    }
    Canvas.Lift();
    const float Middle = (At.Top + At.Bottom) * 0.5f;
    float X = At.Left + 1.f + CastPadX;
    const FInk Ink(Style.Text(CastSize, 650), Style.CInk);
    if (!Cast.Before.IsEmpty()) {
      Text(Canvas, FVector2D(X, Middle), Cast.Before, Ink, EAlign::Start, EAlign::Centre);
      X += Cast.BeforeWidth + CastGap;
    }
    if (!Cast.Part.IsEmpty()) {
      const float High = CastSize * CastCap;
      const float Wide = CapWidth(High, Cast.PartWidth);
      DrawCap(Canvas, FSlateRect(X, Middle - High * 0.5f, X + Wide, Middle + High * 0.5f), Cast.Part, Style.Text(CastSize * CapText, 800));
      X += Wide + CastGap;
    }
    Text(Canvas, FVector2D(X, Middle), Cast.After, Ink, EAlign::Start, EAlign::Centre);
  }

  void DrawMarker(const FSurface& Canvas) const {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const float Em = LaneSize;
    const FVector2D Half(EllipseWide * Em * 0.5, EllipseTall * Em * 0.5);
    const float Stroke = EllipseStroke * Em;
    const float Ring = Canvas.Hair();
    FMesh Mesh(Canvas);
    // The ellipse: its fill, its border (accent at top and bottom, dim at the sides, split at the box's diagonals)
    // and a hairline ring outside.
    const FLinearColor Ground = Style.HudInset.CopyWithNewOpacity(EllipseFill);
    const SlateIndex Hub = Mesh.Corner(MarkerAt, Ground);
    SlateIndex PreviousFill = 0;
    FVector2D Previous = FVector2D::ZeroVector;
    for (int32 Step = 0; Step <= EllipseSteps; ++Step) {
      const float Angle = UE_TWO_PI * Step / EllipseSteps;
      const FVector2D Unit(FMath::Cos(Angle), FMath::Sin(Angle));
      const SlateIndex Rim = Mesh.Corner(MarkerAt + Unit * (Half - FVector2D(Stroke, Stroke)), Ground);
      if (Step > 0) {
        Mesh.Triangle(Hub, PreviousFill, Rim);
        const FVector2D Middle = (Previous + Unit) * 0.5;
        const FLinearColor Edge = FMath::Abs(Middle.X) > FMath::Abs(Middle.Y) ? Style.CAccentDim : Style.CAccent;
        const FVector2D Band[] = {MarkerAt + Previous * (Half - FVector2D(Stroke, Stroke)), MarkerAt + Previous * Half, MarkerAt + Unit * Half,
                                  MarkerAt + Unit * (Half - FVector2D(Stroke, Stroke))};
        Mesh.Convex(Band, Edge);
        const FVector2D Outer[] = {MarkerAt + Previous * Half, MarkerAt + Previous * (Half + FVector2D(Ring, Ring)), MarkerAt + Unit * (Half + FVector2D(Ring, Ring)),
                                   MarkerAt + Unit * Half};
        Mesh.Convex(Outer, Style.CAccentInk);
      }
      PreviousFill = Rim;
      Previous = Unit;
    }
    Mesh.Draw();
    Canvas.Lift();
    // Two chevrons in a box turned to the lane's direction on the screen.
    {
      const FVector2D Size(ArrowWide * Em, ArrowTall * Em);
      const FVector2D Along(FMath::Cos(MarkerAngle), FMath::Sin(MarkerAngle)), Across(-Along.Y, Along.X);
      auto Chevron = [&](float Shift, const FLinearColor& Colour) {
        // (5, 0), (27, 0), (61, 50), (27, 100), (5, 100), (39, 50) in percent of the box, as two convex halves.
        auto At = [&](float X, float Y) { return MarkerAt + Along * ((X / 100.f + Shift - 0.5f) * Size.X) + Across * ((Y / 100.f - 0.5f) * Size.Y); };
        const FVector2D Upper[] = {At(5, 0), At(27, 0), At(61, 50), At(39, 50)};
        const FVector2D Lower[] = {At(39, 50), At(61, 50), At(27, 100), At(5, 100)};
        Mesh.Convex(Upper, Colour);
        Mesh.Convex(Lower, Colour);
      };
      Chevron(0.f, Style.CAccent);
      Chevron(ArrowSecond, Style.CInk);
      Mesh.Draw();
    }
    if (!Caption.IsEmpty()) {
      const float Top = MarkerAt.Y + CaptionDrop * Em;
      const FSlateRect Label(MarkerAt.X - CaptionWidth * 0.5f, Top, MarkerAt.X + CaptionWidth * 0.5f, Top + Em * CaptionSize * LaneLine);
      Fill(Canvas, Label, Style.HudSurface);
      Canvas.Lift();
      TextIn(Canvas, Label, *Caption, FInk(Style.Text(Em * CaptionSize, 700, Style.TrackLabel), Style.CInk), EAlign::Centre, false);
    }
  }

  FSentence Move, Program, Cast, Follow;
  FCyberlaneTransientBox MovePlace, ProgramPlace, CastPlace, FollowPlace;
  FCyberlaneHudText Caption;
  TArray<FLaneMark> Route;
  CyberlaneIcon::FGlyph Shop;
  FVector2D MarkerAt = FVector2D::ZeroVector;
  float MarkerAngle = 0.f;
  float MoveSize = 17.f, ProgramSize = 16.2f, LaneSize = 17.f;
  float CaptionWidth = 0.f, CaptionAt = 0.f;
  bool bMarker = false;
};

}  // namespace Guides

CYBERLANE_REGISTER(Screen, Guides) {
  Registry.Add(TEXT("Guides"), CyberlaneHud::Entry<Guides::SElement>(12, &CyberlaneHud::InMatch));
}
