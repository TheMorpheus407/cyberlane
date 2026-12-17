// The strip at the top centre: both teams' names, portraits and structure pips, the match clock and the takedown
// score. Design: docs/unreal/modules/ui/hud.md, section TeamStrip.cpp. Browser reference: game/hud/teamStrip.ts:12-84,
// ui/hud.css:117-169.
#include "HudElement.h"
#include "TransientLayout.h"

namespace TeamStrip {

using namespace CyberlaneHudPaint;

// hud.css:117-169, in HUD units.
constexpr float HalfLeastWidth = 192.f;
constexpr float ClockLeastWidth = 80.f;
constexpr float HalfPadY = 5.f;
constexpr float RowGap = 4.f;
constexpr float Face = 26.f;
constexpr float FaceGap = 3.f;
constexpr float Pip = 19.f;
constexpr float PipGap = 3.f;
constexpr float GroupGap = 5.f;
constexpr float ClockGap = 4.f;
constexpr float ClockSize = 12.f;
constexpr float ClockTracking = 0.04f;
constexpr float ScoreSize = 20.f;
constexpr float ScoreGap = 7.f;
constexpr float NameTracking = 0.12f;
constexpr float Bezel = 10.f;
// Shares of a pip.
constexpr float PipIcon = 0.68f;
constexpr float PipLock = 0.45f;
constexpr float ShieldedTeam = 0.45f;
constexpr float DownIcon = 0.25f;
constexpr float DestroyedOpacity = 0.52f;
constexpr float DestroyedStroke = 0.85f;
/** The frame's own border, px. */
constexpr float FrameBorder = 1.f;

struct FPlayer {
  FCyberlaneHudText Figure, Seconds;
  CyberlanePortrait::FArt Art;
  cl::view::SeatState State = cl::view::SeatState::Unknown;
  bool bOwn = false;
};

struct FPip {
  FCyberlaneHudText Glyph, Seconds;
  CyberlaneIcon::FGlyph Icon;
  cl::view::PipState State = cl::view::PipState::Up;
  float Health = -1.f;
  /** The first pip of a lane's group (a wider gap stands before it). */
  bool bStartsGroup = false;
};

struct FHalf {
  FCyberlaneHudText Name;
  FString Score;
  int32 ShownScore = MIN_int32;
  cl::view::Team Team = cl::view::Team::A;
  TArray<FPlayer> Players;
  TArray<FPip> Pips;

  void Take(const cl::view::TeamStrip& From, cl::view::Team InTeam) {
    Team = InTeam;
    Name.Set(From.name, true);
    if (From.score != ShownScore) {
      ShownScore = From.score;
      Score = FString::FromInt(From.score);
    }
    Players.SetNum(static_cast<int32>(From.players.size()), EAllowShrinking::No);
    for (int32 Index = 0; Index < Players.Num(); ++Index) {
      const cl::view::StripPlayer& Seat = From.players[Index];
      FPlayer& Player = Players[Index];
      if (Player.Figure.Set(Seat.figure)) Player.Art = CyberlanePortrait::Find(Seat.figure);
      Player.Seconds.Set(Seat.seconds);
      Player.State = Seat.state;
      Player.bOwn = Seat.own;
    }
    int32 Count = 0;
    for (const cl::view::StripLane& Lane : From.lanes) Count += static_cast<int32>(Lane.structures.size());
    Pips.SetNum(Count, EAllowShrinking::No);
    int32 At = 0;
    for (const cl::view::StripLane& Lane : From.lanes) {
      bool bFirst = true;
      for (const cl::view::StripStructure& Structure : Lane.structures) {
        FPip& Shown = Pips[At++];
        if (Shown.Glyph.Set(Structure.glyph)) Shown.Icon = CyberlaneIcon::Find(ECyberlaneIconFamily::Line, Structure.glyph);
        Shown.Seconds.Set(Structure.seconds);
        Shown.State = Structure.state;
        Shown.Health = Structure.health;
        Shown.bStartsGroup = bFirst;
        bFirst = false;
      }
    }
  }

  float RosterWidth(float U) const { return Players.IsEmpty() ? 0.f : Players.Num() * Face * U + (Players.Num() - 1) * FaceGap * U; }

  float PipsWidth(float U) const {
    float Width = 0.f;
    for (int32 Index = 0; Index < Pips.Num(); ++Index) Width += Pip * U + (Index == 0 ? 0.f : (Pips[Index].bStartsGroup ? GroupGap : PipGap) * U);
    return Width;
  }
};

class SElement final : public SCyberlaneHudElement {
public:
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext) {
    SCyberlaneHudElement::Construct(InArgs, InContext);
    Lock = CyberlaneIcon::Find(ECyberlaneIconFamily::Line, FStringView(TEXT("lock")));
  }

  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    const FCyberlaneUiScale& Scale = InContext.Scale;
    const float U = Scale.Unit;
    // Team A is always the left half; which of the view's two strips that is, the own team says.
    const bool bOwnIsA = Frame.self.team != cl::view::Team::B;
    Halves[0].Take(bOwnIsA ? Frame.hud.own : Frame.hud.other, cl::view::Team::A);
    Halves[1].Take(bOwnIsA ? Frame.hud.other : Frame.hud.own, cl::view::Team::B);
    Clock.Set(Frame.hud.clock);

    // Three columns: both halves as wide as the wider one needs, the clock block between them.
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const FSlateFontInfo NameFont = Style.Text(Scale.Text, 800, NameTracking);
    HalfWidth = HalfLeastWidth * U;
    for (const FHalf& Half : Halves) {
      const float Header = Half.RosterWidth(U) + Scale.Pad + Measure(NameFont, *Half.Name, PaintedScale()).X;
      HalfWidth = FMath::Max(HalfWidth, FMath::Max(Header, Half.PipsWidth(U)) + Scale.Pad * 2.f);
    }
    const float Scores = Measure(Style.Mono(ScoreSize * U, 750), Halves[0].Score, PaintedScale()).X + Measure(Style.Mono(ScoreSize * U, 750), Halves[1].Score, PaintedScale()).X +
                         Measure(Style.Mono(ScoreSize * U, 400), Divider(), PaintedScale()).X + ScoreGap * U * 2.f;
    const float ClockText = Measure(Style.Mono(ClockSize * U, 650, ClockTracking), *Clock, PaintedScale()).X;
    ClockWidth = FMath::Max(ClockLeastWidth * U, FMath::Max(Scores, ClockText) + Scale.Pad * 2.f + FrameBorder * 2.f);
    const float Width = HalfWidth * 2.f + ClockWidth + FrameBorder * 2.f;
    const float Left = (static_cast<float>(InContext.Viewport.X) - Width) * 0.5f;
    Box = FSlateRect(Left, Scale.Edge, Left + Width, Scale.Edge + Scale.TopHeight);
    FCyberlaneTransientLayout::Of(InContext).ReportFixed(ECyberlaneFixedPanel::TopStrip, Box);
  }

private:
  /** The score's divider, a literal of the browser's widget (teamStrip.ts:20). */
  static const FString& Divider() {
    static const FString Dot(TEXT("·"));
    return Dot;
  }

  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const FCyberlaneUiScale& Scale = Canvas.Scale();
    const float U = Scale.Unit;
    const float Width = Box.Right - Box.Left, Height = Box.Bottom - Box.Top;
    Frame(Canvas, FSlateRect(0.f, 0.f, Width, Height), Bezel * U);

    // The clock block between the halves.
    const FSlateRect Middle(FrameBorder + HalfWidth, FrameBorder, FrameBorder + HalfWidth + ClockWidth, Height - FrameBorder);
    Blend(Canvas, Middle, Style.HudInset, Style.HudSurface, true);
    const float Hair = Canvas.Hair();
    Fill(Canvas, FSlateRect(Middle.Left, Middle.Top, Middle.Left + Hair, Middle.Bottom), Style.TerminalSeam);
    Fill(Canvas, FSlateRect(Middle.Right - Hair, Middle.Top, Middle.Right, Middle.Bottom), Style.TerminalSeam);
    Canvas.Lift();
    {
      const float ClockLine = ClockSize * U, ScoreLine = ScoreSize * U;
      const float Top = (Middle.Top + Middle.Bottom - ClockLine - ClockGap * U - ScoreLine) * 0.5f;
      const float CentreX = (Middle.Left + Middle.Right) * 0.5f;
      Text(Canvas, FVector2D(CentreX, Top + ClockLine * 0.5f), *Clock, FInk(Style.Mono(ClockSize * U, 650, ClockTracking), Style.HudInkSoft), EAlign::Centre, EAlign::Centre);
      const float ScoreY = Top + ClockLine + ClockGap * U + ScoreLine * 0.5f;
      const FInk DividerInk(Style.Mono(ScoreSize * U, 400), Style.HudInkSoft);
      const FSlateRect Dot = Text(Canvas, FVector2D(CentreX, ScoreY), Divider(), DividerInk, EAlign::Centre, EAlign::Centre);
      Text(Canvas, FVector2D(Dot.Left - ScoreGap * U, ScoreY), Halves[0].Score, FInk(Style.Mono(ScoreSize * U, 750), Style.CTeamA), EAlign::End, EAlign::Centre);
      Text(Canvas, FVector2D(Dot.Right + ScoreGap * U, ScoreY), Halves[1].Score, FInk(Style.Mono(ScoreSize * U, 750), Style.CTeamB), EAlign::Start, EAlign::Centre);
    }
    DrawHalf(Canvas, Halves[0], FSlateRect(FrameBorder, FrameBorder, Middle.Left, Height - FrameBorder), true);
    DrawHalf(Canvas, Halves[1], FSlateRect(Middle.Right, FrameBorder, Width - FrameBorder, Height - FrameBorder), false);
  }

  /** One team's half. bLeft: team A's, which runs towards the clock at its right (roster left, name right, pips from the right). */
  void DrawHalf(const FSurface& Canvas, const FHalf& Half, const FSlateRect& Area, bool bLeft) const {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const FCyberlaneUiScale& Scale = Canvas.Scale();
    const float U = Scale.Unit;
    const FLinearColor TeamColour = Style.TeamColour(Half.Team);
    const FSlateRect In(Area.Left + Scale.Pad, Area.Top + HalfPadY * U, Area.Right - Scale.Pad, Area.Bottom - HalfPadY * U);
    // Two rows that share what the strip's least height leaves over; each centres its content.
    const float Free = FMath::Max(0.f, (In.Bottom - In.Top) - (Face + RowGap + Pip) * U);
    const float HeaderMiddle = In.Top + (Face * U + Free * 0.5f) * 0.5f;
    const float PipsMiddle = In.Bottom - (Pip * U + Free * 0.5f) * 0.5f;
    const int32 Base = Canvas.Layer;

    const float Roster = Half.RosterWidth(U);
    const FInk NameInk(Style.Text(Scale.Text, 800, NameTracking), TeamColour);
    Text(Canvas, FVector2D(bLeft ? In.Right : In.Left, HeaderMiddle), *Half.Name, NameInk, bLeft ? EAlign::End : EAlign::Start, EAlign::Centre);
    float X = bLeft ? In.Left : In.Right - Roster;
    for (const FPlayer& Player : Half.Players) {
      DrawFace(Canvas, Player, FSlateRect(X, HeaderMiddle - Face * U * 0.5f, X + Face * U, HeaderMiddle + Face * U * 0.5f), TeamColour);
      Canvas.Layer = Base;
      X += (Face + FaceGap) * U;
    }

    // The pips in the view's order: team A's from the clock leftwards, team B's from the clock rightwards.
    X = bLeft ? In.Right : In.Left;
    for (int32 Index = 0; Index < Half.Pips.Num(); ++Index) {
      const FPip& Shown = Half.Pips[Index];
      const float Gap = Index == 0 ? 0.f : (Shown.bStartsGroup ? GroupGap : PipGap) * U;
      const float Left = bLeft ? X - Gap - Pip * U : X + Gap;
      DrawPip(Canvas, Shown, FSlateRect(Left, PipsMiddle - Pip * U * 0.5f, Left + Pip * U, PipsMiddle + Pip * U * 0.5f), Half.Team);
      Canvas.Layer = Base;
      X = bLeft ? Left : Left + Pip * U;
    }
    Canvas.Layer = Base + 4;
  }

  void DrawFace(const FSurface& Canvas, const FPlayer& Player, const FSlateRect& Cell, const FLinearColor& TeamColour) const {
    using cl::view::SeatState;
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const FCyberlaneUiScale& Scale = Canvas.Scale();
    const float Hair = Canvas.Hair();
    Fill(Canvas, FSlateRect(Cell.Left, Cell.Bottom, Cell.Right, Cell.Bottom + Hair), Style.CVoid.CopyWithNewOpacity(0.6f));
    Fill(Canvas, Cell, Style.HudRaised);
    Canvas.Lift();
    Portrait(Canvas, Cell.InsetBy(Hair), Player.Art, true,
             Player.State == SeatState::Dead ? ECyberlanePortraitLook::OfflineStrip : Player.State == SeatState::Unknown ? ECyberlanePortraitLook::Unknown : ECyberlanePortraitLook::Normal);
    Canvas.Lift();
    Border(Canvas, Cell, Player.bOwn ? FSides(Style.CAccent) : FSides(Style.AlloyEdge, Style.HudBorderSoft, TeamColour, Style.HudBorderSoft));
    if (Player.State == SeatState::Dead) {
      // The seconds until the respawn; the browser's widget draws "×" when there are none (teamStrip.ts:63).
      static const FString Cross(TEXT("×"));
      FInk Ink(Style.Mono(Scale.Text, 800), Style.CInk);
      Ink.Drop = FVector2D(0.0, 1.0);
      Ink.DropColour = Style.CVoid;
      Text(Canvas, FVector2D((Cell.Left + Cell.Right) * 0.5, (Cell.Top + Cell.Bottom) * 0.5), Player.Seconds.IsEmpty() ? Cross : *Player.Seconds, Ink, EAlign::Centre,
           EAlign::Centre);
    } else if (Player.State == SeatState::Unknown) {
      static const FString Question(TEXT("?"));
      FInk Ink(Style.Mono(Scale.Micro, 800), Style.HudInkSoft);
      Ink.Drop = FVector2D(0.0, 1.0);
      Ink.DropColour = Style.CVoid;
      Text(Canvas, FVector2D(Cell.Right - Hair - 1.f, Cell.Bottom - Hair), Question, Ink, EAlign::End, EAlign::End);
    }
  }

  void DrawPip(const FSurface& Canvas, const FPip& Shown, const FSlateRect& Cell, cl::view::Team Team) const {
    using cl::view::PipState;
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const FCyberlaneUiScale& Scale = Canvas.Scale();
    const float Hair = Canvas.Hair();
    const float Side = Cell.Right - Cell.Left;
    const FLinearColor TeamColour = Style.TeamColour(Team);
    const bool bDestroyed = Shown.State == PipState::Destroyed;
    const bool bOpen = Shown.State == PipState::Open;
    // A destroyed pip is dimmed as a whole.
    const FSurface Pip_{Canvas.Out, Canvas.Layer, Canvas.Geometry, Canvas.Context, Canvas.Opacity * (bDestroyed ? DestroyedOpacity : 1.f)};
    Fill(Pip_, Cell, bOpen ? Style.TeamDim(Team) : Style.HudInset);
    Border(Pip_, Cell, bOpen ? TeamColour : Style.HudBorderSoft);
    Pip_.Lift();
    const FLinearColor Ink = bDestroyed ? Style.CInk3 : Shown.State == PipState::Shielded ? FCyberlaneUiStyle::Mix(TeamColour, ShieldedTeam, Style.HudInkSoft) : TeamColour;
    const FVector2D Centre((Cell.Left + Cell.Right) * 0.5, (Cell.Top + Cell.Bottom) * 0.5);
    const float Half = Side * PipIcon * 0.5f;
    Icon(Pip_, FSlateRect(Centre.X - Half, Centre.Y - Half, Centre.X + Half, Centre.Y + Half), Shown.Icon,
         Shown.State == PipState::Down ? Ink.CopyWithNewOpacity(DownIcon) : Ink);
    Pip_.Lift();
    if (Shown.State == PipState::Shielded) {
      const FSlateRect Corner(Cell.Right - Hair - Side * PipLock, Cell.Bottom - Hair - Side * PipLock, Cell.Right - Hair, Cell.Bottom - Hair);
      Fill(Pip_, Corner, Style.HudInset);
      Pip_.Lift();
      Icon(Pip_, Corner, Lock, Style.CInk);
    } else if (bDestroyed) {
      // A line through the centre, rising to the right, 85 % of the pip long.
      const FVector2D Reach = FVector2D(1.0, -1.0).GetSafeNormal() * Side * DestroyedStroke * 0.5;
      FMesh Mesh(Pip_);
      Mesh.Stroke(Centre - Reach, Centre + Reach, Hair, Ink);
      Mesh.Draw();
    } else if (Shown.State == PipState::Down && !Shown.Seconds.IsEmpty()) {
      FInk Seconds(Style.Mono(Scale.Micro, 750), Style.CInk);
      Seconds.Drop = FVector2D(0.0, 1.0);
      Seconds.DropColour = Style.CVoid;
      Text(Pip_, Centre, *Shown.Seconds, Seconds, EAlign::Centre, EAlign::Centre);
    }
    if ((Shown.State == PipState::Up || bOpen) && Shown.Health >= 0.f) {
      Fill(Pip_, FSlateRect(Cell.Left, Cell.Bottom - Hair, Cell.Left + Side * FMath::Min(Shown.Health, 1.f), Cell.Bottom), TeamColour);
    }
  }

  FHalf Halves[2];
  FCyberlaneHudText Clock;
  CyberlaneIcon::FGlyph Lock;
  float HalfWidth = 0.f;
  float ClockWidth = 0.f;
};

}  // namespace TeamStrip

CYBERLANE_REGISTER(Screen, TeamStrip) {
  Registry.Add(TEXT("TeamStrip"), CyberlaneHud::Entry<TeamStrip::SElement>(10, &CyberlaneHud::InMatch));
}
