// The own Operative's panel at the bottom left: portrait, figure name, Credits, the three meters, six stats, the
// status chip and the camp buff chips above it. Design: docs/unreal/modules/ui/hud.md, section OperativePanel.cpp.
// Browser reference: game/hud/operativePanel.ts:21-91, ui/hud.css:37-114, ui/concealment.css:3-7.
#include "HudElement.h"
#include "TransientLayout.h"

namespace OperativePanel {

using namespace CyberlaneHudPaint;

// Lengths in HUD units (hud.css), as the sheet lists them.
constexpr float FaceColumn = 72.f;
constexpr float ColumnGap = 7.f;
constexpr float RowGap = 3.f;
constexpr float HeadHeight = 17.f;
constexpr float HeadPad = 2.f;
constexpr float NameSize = 14.f;
constexpr float NameTracking = 0.08f;
constexpr float CreditSize = 11.f;
constexpr float CreditMarkSide = 15.f;
constexpr float CreditGap = 4.f;
constexpr float MeterHeight = 16.f;
constexpr float MeterPad = 5.f;
constexpr float MeterSize = 10.f;
constexpr float StatsPad = 5.f;
constexpr float StatIcon = 12.f;
constexpr float StatGap = 3.f;
constexpr float StatSize = 10.f;
constexpr float StatLine = 1.2f;
constexpr float Bezel = 10.f;
constexpr int32 MeterCount = 3;
constexpr int32 StatCount = 6;
/** The face's fade over its lowest part. */
constexpr float FaceFade = 0.18f;
// Plain pixels (the chips above the panel).
constexpr float ChipLift = 5.f;
constexpr float BuffLiftWithStatus = 31.f;
constexpr float StatusPadX = 7.f, StatusPadY = 3.f;
constexpr float BodyLine = 1.4f;
constexpr float BuffGap = 4.f;
constexpr float BuffGlyph = 13.f;
constexpr float BuffPadX = 5.f, BuffPadTop = 4.f, BuffPadBottom = 5.f;
constexpr float ConcealDash = 3.f;
// The meter's gloss (hud.css:79-83): shares of the meter colour mixed into --hud-inset, and the gloss's stops.
constexpr float FillFrom = 0.55f, FillTo = 0.35f, TopLine = 0.78f;
constexpr float GlossSplit = 0.52f;
const FLinearColor GlossDark(0.f, 0.f, 0.f, 0x55 / 255.f);
const FLinearColor GlossLight(1.f, 1.f, 1.f, 0x11 / 255.f);
constexpr float FillEdge = 2.f;

struct FMeter {
  FCyberlaneHudText Label, Value;
  /** The fill as shown: it moves to the view's over the style's MeterTime, linearly. */
  float Shown = 0.f, From = 0.f, To = 0.f, Elapsed = 0.f;
  bool bSeen = false;
};

struct FBuff {
  FCyberlaneHudText Name, Time;
  CyberlaneIcon::FGlyph Glyph;
  float Fill = 0.f;
  bool bLow = false;
};

class SElement final : public SCyberlaneHudElement {
public:
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext) {
    SCyberlaneHudElement::Construct(InArgs, InContext);
    static const TCHAR* const Names[StatCount] = {TEXT("damage"), TEXT("speed"), TEXT("range"), TEXT("move"), TEXT("plating"), TEXT("firewall")};
    for (int32 Index = 0; Index < StatCount; ++Index) StatGlyphs[Index] = CyberlaneIcon::Find(ECyberlaneIconFamily::Line, FStringView(Names[Index]));
    FaceGround.AngleDegrees = 145.f;
    FaceGround.Stops = {{0.f, InContext.Style->HudRaised}, {1.f, InContext.Style->HudInset}};
    MeterColours[0] = InContext.Style->CIntegrity;
    MeterColours[1] = InContext.Style->CBw;
    MeterColours[2] = InContext.Style->CEn;
  }

  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    const cl::view::OperativePanel& Panel = Frame.hud.panel;
    const FCyberlaneUiScale& Scale = InContext.Scale;
    const float U = Scale.Unit;

    if (Figure.Set(Panel.figure)) Face = CyberlanePortrait::Find(Panel.figure);
    Name.Set(Panel.name, true);
    Credits.Set(Panel.credits);
    Team = Frame.self.team;
    for (int32 Index = 0; Index < MeterCount; ++Index) {
      FMeter& Meter = Meters[Index];
      const bool bHas = Index < static_cast<int32>(Panel.meters.size());
      Meter.Label.Set(bHas ? Panel.meters[Index].label : cl::view::Text());
      Meter.Value.Set(bHas ? Panel.meters[Index].value : cl::view::Text());
      const float Target = bHas ? FMath::Clamp(Panel.meters[Index].fill, 0.f, 1.f) : 0.f;
      if (!Meter.bSeen) {
        Meter.bSeen = true;
        Meter.Shown = Meter.From = Meter.To = Target;
      } else if (Target != Meter.To) {
        Meter.From = Meter.Shown;
        Meter.To = Target;
        Meter.Elapsed = 0.f;
      }
      Meter.Elapsed += static_cast<float>(Frame.delta);
      Meter.Shown = FMath::Lerp(Meter.From, Meter.To, FMath::Clamp(Meter.Elapsed / InContext.Style->MeterTime, 0.f, 1.f));
    }
    for (int32 Index = 0; Index < StatCount; ++Index)
      Stats[Index].Set(Index < static_cast<int32>(Panel.stats.size()) ? Panel.stats[Index].value : cl::view::Text());
    bOffline = !Panel.respawn.empty();
    bConcealed = !bOffline && Panel.hidden;
    Status.Set(bOffline ? Panel.respawn : Panel.status);
    Buffs.SetNum(static_cast<int32>(Panel.buffs.size()), EAllowShrinking::No);
    for (int32 Index = 0; Index < Buffs.Num(); ++Index) {
      const cl::view::BuffBadge& Badge = Panel.buffs[Index];
      FBuff& Buff = Buffs[Index];
      if (Buff.Name.Set(Badge.name)) Buff.Glyph = CyberlaneIcon::Find(ECyberlaneIconFamily::Buff, Badge.name);
      Buff.Time.Set(Badge.time);
      Buff.Fill = FMath::Clamp(Badge.fill, 0.f, 1.f);
      Buff.bLow = Badge.low;
    }

    // Left and bottom at the HUD's edge; the height is the content's (head and three meters beside the face, the stats under both).
    const float Width = InContext.Style->HudOperativeUnits * U;
    const float Details = (HeadHeight + MeterCount * MeterHeight + MeterCount * RowGap) * U;
    const float StatsRow = InContext.Scale.Unit * (StatsPad + FMath::Max(StatIcon, StatSize * StatLine)) + 1.f;
    const float Height = Scale.Pad * 2.f + Details + ColumnGap * U + StatsRow;
    Box = FSlateRect(Scale.Edge, InContext.Viewport.Y - Scale.Edge - Height, Scale.Edge + Width, InContext.Viewport.Y - Scale.Edge);
    FCyberlaneTransientLayout::Of(InContext).ReportFixed(ECyberlaneFixedPanel::OwnPanel, Box);
  }

private:
  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const FCyberlaneUiScale& Scale = Canvas.Scale();
    const float U = Scale.Unit;
    const float Width = Box.Right - Box.Left, Height = Box.Bottom - Box.Top;
    const FLinearColor TeamColour = Style.TeamColour(Team);
    Frame(Canvas, FSlateRect(0.f, 0.f, Width, Height), Bezel * U);

    const float Details = (HeadHeight + MeterCount * MeterHeight + MeterCount * RowGap) * U;
    const FSlateRect FaceBox(Scale.Pad, Scale.Pad, Scale.Pad + FaceColumn * U, Scale.Pad + Details);
    const float Hair = Canvas.Hair();
    // The face: a ring outside its border, the ground, the picture, the fade, then the border over the picture's edge.
    Border(Canvas, FaceBox.ExtendBy(Hair), Style.HudInset);
    Gradient(Canvas, FaceBox, FaceGround);
    Canvas.Lift();
    const FSlateRect Picture = FaceBox.InsetBy(Hair);
    Portrait(Canvas, Picture, Face, true, bOffline ? ECyberlanePortraitLook::OfflinePanel : ECyberlanePortraitLook::Normal);
    Canvas.Lift();
    Blend(Canvas, FSlateRect(Picture.Left, Picture.Bottom - (Picture.Bottom - Picture.Top) * FaceFade, Picture.Right, Picture.Bottom),
          Style.HudInset.CopyWithNewOpacity(0.f), Style.HudInset, true);
    Border(Canvas, FaceBox, FSides(Style.AlloyEdge, Style.HudBorder, TeamColour, Style.HudBorder));

    // The details beside the face.
    const float Left = FaceBox.Right + ColumnGap * U, Right = Width - Scale.Pad;
    float Y = Scale.Pad;
    {
      const FSlateRect Head(Left + HeadPad * U, Y, Right - HeadPad * U, Y + HeadHeight * U);
      const FInk Gold(Style.Mono(CreditSize * U, 650), Style.CGold);
      const FInk GoldSmall(Style.Mono(Scale.Micro, 650), Style.CGold);
      // "CR" stands in the browser's drawing code (operativePanel.ts:34), not in its model: the widget's own.
      static const FString CreditUnit(TEXT("CR"));
      const float Middle = (Head.Top + Head.Bottom) * 0.5f;
      float X = Head.Right;
      X = Text(Canvas, FVector2D(X, Middle), CreditUnit, GoldSmall, EAlign::End, EAlign::Centre).Left - CreditGap * U;
      X = Text(Canvas, FVector2D(X, Middle), *Credits, Gold, EAlign::End, EAlign::Centre).Left - CreditGap * U;
      const float Mark = CreditMarkSide * U;
      CreditMark(Canvas, FSlateRect(X - Mark, Middle - Mark * 0.5f, X, Middle + Mark * 0.5f));
      X -= Mark + NameGap();
      TextIn(Canvas, FSlateRect(Head.Left, Head.Top, FMath::Max(Head.Left, X), Head.Bottom), *Name,
             FInk(Style.Text(NameSize * U, 700, NameTracking), Style.CInk));
      Y = Head.Bottom + RowGap * U;
    }
    for (int32 Index = 0; Index < MeterCount; ++Index) {
      DrawMeter(Canvas, FSlateRect(Left, Y, Right, Y + MeterHeight * U), Meters[Index], MeterColours[Index]);
      Y += (MeterHeight + RowGap) * U;
    }

    // The stats under both columns.
    const float StatsTop = FaceBox.Bottom + ColumnGap * U;
    Fill(Canvas, FSlateRect(Scale.Pad, StatsTop, Right, StatsTop + Hair), Style.HudBorderSoft);
    const FSlateRect StatsBox(Scale.Pad, StatsTop + Hair + StatsPad * U, Right, Height - Scale.Pad);
    const float Cell = (StatsBox.Right - StatsBox.Left) / StatCount;
    const FInk StatInk(Style.Mono(StatSize * U, 600), Style.CInk);
    for (int32 Index = 0; Index < StatCount; ++Index) {
      const float CellLeft = StatsBox.Left + Cell * Index;
      if (Index > 0) Fill(Canvas, FSlateRect(CellLeft, StatsBox.Top, CellLeft + Hair, StatsBox.Bottom), Style.HudBorderSoft);
      const float Icon_ = StatIcon * U;
      const float TextWidth = Measure(StatInk.Font, *Stats[Index], Canvas.PixelScale()).X;
      const float Content = Icon_ + StatGap * U + TextWidth;
      const float X = CellLeft + (Cell - Content) * 0.5f;
      const float Middle = (StatsBox.Top + StatsBox.Bottom) * 0.5f;
      Icon(Canvas, FSlateRect(X, Middle - Icon_ * 0.5f, X + Icon_, Middle + Icon_ * 0.5f), StatGlyphs[Index], Style.HudInkSoft);
      Text(Canvas, FVector2D(X + Icon_ + StatGap * U, Middle), *Stats[Index], StatInk, EAlign::Start, EAlign::Centre);
    }

    DrawChips(Canvas, Width);
  }

  /** The gap between the name and the Credits block (hud.css:57: --s-1). */
  float NameGap() const { return Context->Style->S1; }

  void DrawMeter(const FSurface& Canvas, const FSlateRect& Row, const FMeter& Meter, const FLinearColor& Colour) const {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const float U = Canvas.Scale().Unit;
    const float Hair = Canvas.Hair();
    Fill(Canvas, Row, Style.HudTrack);
    const FSlateRect In = Row.InsetBy(Hair);
    const float FillWidth = (In.Right - In.Left) * Meter.Shown;
    if (FillWidth > 0.f) {
      const FSlateRect Filled(In.Left, In.Top, In.Left + FillWidth, In.Bottom);
      FMesh Mesh(Canvas);
      Mesh.BlendQuad(Filled, FCyberlaneUiStyle::Mix(Colour, FillFrom, Style.HudInset), FCyberlaneUiStyle::Mix(Colour, FillTo, Style.HudInset), false);
      // The gloss from the bottom up: dark to clear at the split, then a faint light that fades to the top.
      const float Split = In.Bottom - (In.Bottom - In.Top) * GlossSplit;
      Mesh.BlendQuad(FSlateRect(Filled.Left, Split, Filled.Right, Filled.Bottom), GlossDark.CopyWithNewOpacity(0.f), GlossDark, true);
      Mesh.BlendQuad(FSlateRect(Filled.Left, Filled.Top, Filled.Right, Split), GlossLight.CopyWithNewOpacity(0.f), GlossLight, true);
      Mesh.Draw();
      Fill(Canvas, FSlateRect(Filled.Left, Filled.Top, Filled.Right, Filled.Top + Hair), FCyberlaneUiStyle::Mix(Colour, TopLine, FLinearColor::White));
      Fill(Canvas, FSlateRect(Filled.Left, Filled.Bottom - Hair, Filled.Right, Filled.Bottom), GlossDark);
      // The right edge; a depleted meter (no fill) has none.
      const float Edge = FMath::Min(Canvas.Hair(FillEdge), FillWidth);
      Fill(Canvas, FSlateRect(Filled.Right - Edge, Filled.Top, Filled.Right, Filled.Bottom), Colour);
    }
    Border(Canvas, Row, Style.HudBorderSoft);
    Canvas.Lift();
    const FSlateRect Texts(Row.Left + MeterPad * U, Row.Top, Row.Right - MeterPad * U, Row.Bottom);
    const float ValueLeft = TextIn(Canvas, Texts, *Meter.Value, FInk(Style.Mono(MeterSize * U, 750), Style.CInk).Shadowed(Style), EAlign::End, false).Left;
    TextIn(Canvas, FSlateRect(Texts.Left, Texts.Top, ValueLeft - Style.S1, Texts.Bottom), *Meter.Label,
           FInk(Style.Mono(MeterSize * U, 550), Style.CInk).Shadowed(Style));
  }

  /** The status chip and the buff chips above the panel (outside the element's box, which is the panel's). */
  void DrawChips(const FSurface& Canvas, float Width) const {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const FCyberlaneUiScale& Scale = Canvas.Scale();
    const float Hair = Canvas.Hair();
    if (!Status.IsEmpty()) {
      const FInk Ink(Style.Text(Scale.Text), bOffline ? Style.CWarn : bConcealed ? Style.CConceal : Style.HudInkSoft);
      const float TextWidth = Measure(Ink.Font, *Status, Canvas.PixelScale()).X;
      const float ChipHeight = Scale.Text * BodyLine + StatusPadY * 2.f + Hair * 2.f;
      const FSlateRect Chip(Width - TextWidth - StatusPadX * 2.f - Hair * 2.f, -ChipLift - ChipHeight, Width, -ChipLift);
      Fill(Canvas, Chip, Style.HudSurface);
      if (bConcealed) {
        DashedBorder(Canvas, Chip, Style.CConcealLine, ConcealDash);
      } else {
        Border(Canvas, Chip, Style.HudBorder);
      }
      Canvas.Lift();
      TextIn(Canvas, Chip, *Status, Ink, EAlign::Centre, false);
    }
    if (Buffs.IsEmpty()) return;
    const float ChipHeight = FMath::Max(BuffGlyph, Scale.Micro) + BuffPadTop + BuffPadBottom + Hair * 2.f;
    float X = 0.f;
    float Bottom = -(Status.IsEmpty() ? ChipLift : BuffLiftWithStatus);
    const int32 Base = Canvas.Layer;
    for (const FBuff& Buff : Buffs) {
      const FInk Ink(Style.Mono(Scale.Micro, 650), Buff.bLow ? Style.CWarn : Style.HudInkSoft);
      const float NameWidth = Measure(Ink.Font, *Buff.Name, Canvas.PixelScale()).X;
      const float TimeWidth = Measure(Ink.Font, *Buff.Time, Canvas.PixelScale()).X;
      const float ChipWidth = BuffPadX * 2.f + Hair * 2.f + BuffGlyph + BuffGap + NameWidth + BuffGap + TimeWidth;
      if (X > 0.f && X + ChipWidth > Width) {
        // The row wraps upward: the first row stays nearest to the panel.
        X = 0.f;
        Bottom -= ChipHeight + BuffGap;
      }
      const FSlateRect Chip(X, Bottom - ChipHeight, X + ChipWidth, Bottom);
      Canvas.Layer = Base;
      Fill(Canvas, Chip, Style.HudSurface);
      Border(Canvas, Chip, FSides(Style.AlloyEdge, Style.TerminalSeam, Style.TerminalSeam, Style.TerminalSeam));
      Canvas.Lift();
      Fill(Canvas, FSlateRect(Chip.Left, Chip.Bottom - Hair, Chip.Left + ChipWidth * Buff.Fill, Chip.Bottom), Style.CAccent);
      const float Middle = Chip.Top + Hair + BuffPadTop + FMath::Max(BuffGlyph, Scale.Micro) * 0.5f;
      float At = Chip.Left + Hair + BuffPadX;
      Icon(Canvas, FSlateRect(At, Middle - BuffGlyph * 0.5f, At + BuffGlyph, Middle + BuffGlyph * 0.5f), Buff.Glyph, Style.CAccent);
      At += BuffGlyph + BuffGap;
      Text(Canvas, FVector2D(At, Middle), *Buff.Name, Ink, EAlign::Start, EAlign::Centre);
      Text(Canvas, FVector2D(At + NameWidth + BuffGap, Middle), *Buff.Time, Ink, EAlign::Start, EAlign::Centre);
      X += ChipWidth + BuffGap;
    }
  }

  FCyberlaneHudText Figure, Name, Credits, Status;
  CyberlanePortrait::FArt Face;
  cl::view::Team Team = cl::view::Team::A;
  FMeter Meters[MeterCount];
  FLinearColor MeterColours[MeterCount];
  FCyberlaneHudText Stats[StatCount];
  CyberlaneIcon::FGlyph StatGlyphs[StatCount];
  TArray<FBuff> Buffs;
  FCyberlaneUiGradient FaceGround;
  bool bOffline = false;
  bool bConcealed = false;
};

}  // namespace OperativePanel

CYBERLANE_REGISTER(Screen, OperativePanel) {
  Registry.Add(TEXT("OperativePanel"), CyberlaneHud::Entry<OperativePanel::SElement>(10, &CyberlaneHud::InMatch));
}
