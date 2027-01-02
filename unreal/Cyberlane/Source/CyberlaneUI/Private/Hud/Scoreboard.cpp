// The table of both teams while the scoreboard key is held. Design: docs/unreal/modules/ui/hud.md, section
// Scoreboard.cpp. Browser reference: game/hud/scoreboard.ts:7-70, ui/hud-dialogs.css:13-40.
#include "Scoreboard.h"

#include "Common/KeyMap.h"
#include "Common/STooltip.h"
#include "Common/UiText.h"
#include "HudDialog.h"

namespace Scoreboard {

using namespace CyberlaneHudPaint;

// hud-dialogs.css:13-40, in HUD units unless said.
constexpr float WidthVw = 84.f, WidthPx = 1100.f;
constexpr float BelowStrip = 8.f;       // px under the top strip's least height
constexpr float ScrollVh = 57.f;
constexpr float Bezel = 16.f, FramePad = 5.f;  // px
constexpr float ContentPad = 9.f, TableGap = 8.f;
constexpr float CellPadY = 4.f, CellPadX = 6.f;
constexpr float TeamEdge = 3.f;         // px, the table's left border
constexpr float HeadLine = 1.3f, HeadTracking = 0.06f;
constexpr float PlayerShare = 0.19f, PlayerVw = 16.f, PlayerPx = 150.f;
// The player's column grows with its longest name up to this share of the table: at the browser's 150 px
// "assassin bot" was cut beside an empty half of the table.
constexpr float PlayerMost = 0.3f;
constexpr float FaceSide = 28.f, FaceGap = 6.f;
// The player's two lines: the name, and under it the figure's name as a label.
constexpr float NameLine = 1.2f, FigureLine = 1.3f;
constexpr float ProgramIcon = 14.f, ProgramGap = 4.f, ProgramApart = 8.f;
constexpr float BodyLine = 1.4f;
constexpr float OwnTint = 0.13f, OwnBlendTo = 0.45f;
constexpr int32 ScoreColumns = 4;
constexpr int32 ColumnCount = 8;
constexpr float WheelStep = 48.f;       // px per notch
/** A figure the viewer does not know, and an empty build (the sheet's dash). */
const TCHAR* const Dash = TEXT("—");
// The column heads stand in the browser's drawing code (scoreboard.ts:13), shown in capitals.
const TCHAR* const Heads[ColumnCount] = {TEXT(""), TEXT("K"), TEXT("D"), TEXT("A"), TEXT("LAST HITS"), TEXT("CREDITS"), TEXT("BUILD COST"), TEXT("PUBLIC BUILD")};

const FString& OrDash(const FString& Text) {
  static const FString DashText(Dash);
  return Text.IsEmpty() ? DashText : Text;
}

/** The label of the scoreboard's key from the settings' key list. */
FString KeyLabel(const cl::view::Frame& Frame) {
  for (const cl::view::Setting& Setting : Frame.settings.settings)
    if (Setting.kind == cl::view::SettingKind::Key && Setting.id == "scoreboard") return CyberlaneKeyMap::Label(Setting.key, Setting.shift).ToString();
  return FString();
}

class SElement final : public SCyberlaneHudDialog {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    const FCyberlaneUiScale& Scale = InContext.Scale;
    const float Width = FMath::Min(Scale.Vw(WidthVw), WidthPx);
    const float Inset = FramePad + 1.f;
    Tables.Take(InContext, Width - Inset * 2.f - ContentPad * Scale.Unit * 2.f, PaintedScale());
    const FString Label = KeyLabel(Frame);
    if (Label != Key) Key = Label;
    const float Content = Tables.Height() + ContentPad * Scale.Unit * 2.f;
    ViewHeight = FMath::Min(Content, Scale.Vh(ScrollVh));
    Scroll = FMath::Clamp(Scroll, 0.f, FMath::Max(0.f, Content - ViewHeight));
    const float Top = Scale.Edge + Scale.TopHeight + BelowStrip;
    const float Left = (static_cast<float>(InContext.Viewport.X) - Width) * 0.5f;
    Box = FSlateRect(Left, Top, Left + Width, Top + Inset * 2.f + CyberlaneHudDialog::HeadHeight(InContext) + ViewHeight);
    // The boxes Draw makes, for the tooltip of what the pointer rests on.
    const float ViewTop = Inset + CyberlaneHudDialog::HeadHeight(InContext);
    Tables.FollowTip(*this, Pointer, FSlateRect(Inset, ViewTop, Width - Inset, ViewTop + ViewHeight),
                     FVector2D(Inset + ContentPad * Scale.Unit, ViewTop + ContentPad * Scale.Unit - Scroll));
  }

private:
  virtual void Draw(const FSurface& Surface) const override {
    const float U = Surface.Scale().Unit;
    const FSlateRect Dialog(0.f, 0.f, Box.Right - Box.Left, Box.Bottom - Box.Top);
    Frame(Surface, Dialog, Bezel);
    const FSlateRect Inside = Dialog.InsetBy(FramePad + 1.f);
    static const FString Title(TEXT("Scoreboard"));
    CyberlaneHudDialog::DrawHead(Surface, Inside, Title, false, Pointer, Key.IsEmpty() ? FString(TEXT(" ")) : Key);
    Surface.Lift();
    const FSlateRect View(Inside.Left, Inside.Top + CyberlaneHudDialog::HeadHeight(Surface.Context), Inside.Right, Inside.Bottom);
    {
      const CyberlaneHudDialog::FClip Clip(Surface, View);
      Tables.Draw(Surface, FVector2D(View.Left + ContentPad * U, View.Top + ContentPad * U - Scroll));
    }
    Surface.Layer += 3;
    CyberlaneHudDialog::DrawScrollThumb(Surface, View, Tables.Height() + ContentPad * U * 2.f, Scroll);
  }

  virtual void OnWheel(float Notches) override { Scroll -= Notches * WheelStep; }

  FCyberlaneScoreTables Tables;
  FString Key;
  float Scroll = 0.f, ViewHeight = 0.f;
};

bool Shown(const cl::view::Frame& Frame) {
  return Frame.screen == cl::view::Screen::Match && Frame.hud.scoreboard.shown && !Frame.hud.scoreboard.ended;
}

}  // namespace Scoreboard

void FCyberlaneScoreTables::Take(const FCyberlaneUiContext& Context, float Width, float PixelScale) {
  using namespace Scoreboard;
  const cl::view::Frame& Frame = *Context.Frame;
  const cl::view::Hud& Hud = Frame.hud;
  const FCyberlaneUiStyle& Style = *Context.Style;
  const FCyberlaneUiScale& Scale = Context.Scale;
  const float U = Scale.Unit;
  // Team A first; the names say which of the two is the viewer's.
  const bool bOwnIsA = Frame.self.team != cl::view::Team::B;
  TeamNames[0].Set(bOwnIsA ? Hud.own.name : Hud.other.name, true);
  TeamNames[1].Set(bOwnIsA ? Hud.other.name : Hud.own.name, true);

  int32 Count = 0;
  for (int32 Team = 0; Team < 2; ++Team) {
    RowCounts[Team] = 0;
    for (const cl::view::ScoreRow& From : Hud.scoreboard.rows) {
      if (RelationTeam(From.relation, Frame.self.team) != Teams[Team]) continue;
      if (Rows.Num() <= Count) Rows.AddDefaulted();
      FRow& Row = Rows[Count++];
      ++RowCounts[Team];
      Row.Team = Teams[Team];
      Row.bSecondTeam = Team == 1;
      Row.bOwn = From.own;
      Row.Name.Set(From.name);
      if (Row.Figure.Set(From.figure)) {
        Row.Face = CyberlanePortrait::Find(From.figure);
        Row.FigureName = CyberlaneUiText::Upper(*Row.Figure);
      }
      const int32 Values[ScoreColumns] = {From.kills, From.deaths, From.assists, From.lastHits};
      for (int32 Index = 0; Index < ScoreColumns; ++Index) {
        if (Values[Index] == Row.ScoreValues[Index]) continue;
        Row.ScoreValues[Index] = Values[Index];
        Row.Scores[Index] = Values[Index] < 0 ? FString(Dash) : FString::FromInt(Values[Index]);
      }
      Row.Credits.Set(From.credits);
      Row.Price.Set(From.price);
      Row.Augments.Set(From.augments);
      Row.Programs.SetNum(static_cast<int32>(From.programs.size()), EAllowShrinking::No);
      for (int32 Index = 0; Index < Row.Programs.Num(); ++Index) {
        FProgram& Program = Row.Programs[Index];
        const cl::view::ScoreProgram& Source = From.programs[Index];
        const bool bIcon = Program.Icon.Set(Source.icon);
        if (Program.Tint.Set(Source.tint) || bIcon) Program.Tile = CyberlaneProgramIcon::Find(Source.icon, Source.tint);
        Program.Name.Set(Source.name);
        Program.Tip.Set(Source.tip);
      }
    }
  }
  Rows.SetNum(Count, EAllowShrinking::No);

  // Columns: the player's share, six columns as narrow as their content, the build in the rest.
  TableWidth = Width;
  const float Inner = Width - TeamEdge - 1.f;
  PadX = CellPadX * U;
  PadY = CellPadY * U;
  const FSlateFontInfo HeadFont = Style.Mono(Scale.Micro, 650, HeadTracking);
  const FSlateFontInfo NumberFont = Style.Mono(Scale.Text, 650);
  float Narrow[6];
  for (int32 Column = 0; Column < 6; ++Column) {
    Narrow[Column] = static_cast<float>(Measure(HeadFont, Heads[Column + 1], PixelScale).X);
    for (const FRow& Row : Rows) {
      const FString& Cell = Column < ScoreColumns ? Row.Scores[Column] : OrDash(Column == 4 ? *Row.Credits : *Row.Price);
      Narrow[Column] = FMath::Max(Narrow[Column], static_cast<float>(Measure(NumberFont, Cell, PixelScale).X));
    }
  }
  // The player's column: the browser's width, wider where the longest name asks for it.
  const FSlateFontInfo NameFont = Style.Text(Scale.Text, 700);
  const FSlateFontInfo FigureFont = Style.Mono(Scale.Micro, 650, HeadTracking);
  float Player = FMath::Min(Inner * PlayerShare, FMath::Min(Scale.Vw(PlayerVw), PlayerPx));
  const auto BesideName = [&](const FRow& Row) { return PadX * 2.f + (Row.Face.Index != INDEX_NONE ? FaceSide * U + FaceGap : 0.f); };
  for (const FRow& Row : Rows) {
    const float Words = FMath::Max(static_cast<float>(Measure(NameFont, *Row.Name, PixelScale).X), static_cast<float>(Measure(FigureFont, Row.FigureName, PixelScale).X));
    Player = FMath::Max(Player, FMath::Min(Inner * PlayerMost, BesideName(Row) + FMath::CeilToFloat(Words) + 1.f));
  }
  for (FRow& Row : Rows) Row.bNameCut = static_cast<float>(Measure(NameFont, *Row.Name, PixelScale).X) > Player - BesideName(Row);
  Columns[0] = TeamEdge;
  Columns[1] = Columns[0] + Player;
  for (int32 Column = 0; Column < 6; ++Column) Columns[Column + 2] = Columns[Column + 1] + Narrow[Column] + PadX * 2.f;
  Columns[8] = Width - 1.f;

  // Rows: as high as the face, or as the build's lines; a build lower than its row stands in the row's middle.
  HeadHeight = Scale.Micro * HeadLine + PadY * 2.f;
  const float BuildWidth = FMath::Max(1.f, Columns[8] - Columns[7] - PadX * 2.f);
  BuildLine = Scale.Text * BodyLine;
  const FSlateFontInfo ProgramFont = Style.Text(Scale.Text, 650);
  float Top = 0.f;
  int32 RowIndex = 0;
  for (int32 Team = 0; Team < 2; ++Team) {
    // A table as Draw paints it: its top line, the head, the rows, its bottom line.
    Top += 1.f + HeadHeight;
    for (int32 Index = 0; Index < RowCounts[Team]; ++Index) {
      FRow& Row = Rows[RowIndex++];
      float Y = Row.Augments.IsEmpty() ? 0.f : Scale.Micro * BodyLine;
      float X = 0.f;
      for (FProgram& Program : Row.Programs) {
        Program.Wide = ProgramIcon * U + ProgramGap + static_cast<float>(Measure(ProgramFont, *Program.Name, PixelScale).X);
        if (X > 0.f && X + Program.Wide > BuildWidth) {
          X = 0.f;
          Y += BuildLine;
        }
        Program.At = FVector2D(X, Y);
        X += Program.Wide + ProgramApart;
      }
      const float Build = Row.Programs.IsEmpty() ? FMath::Max(Y, Scale.Micro * BodyLine) : Y + BuildLine;
      const float Cell = FMath::Max(FaceSide * U, Build);
      Row.BuildDown = (Cell - Build) * 0.5f;
      Row.Height = Cell + PadY * 2.f + 1.f;
      Row.Top = Top;
      Top += Row.Height;
    }
    Top += 1.f + (Team == 0 ? TableGap * U : 0.f);
  }
  TotalHeight = Top;
}

void FCyberlaneScoreTables::Draw(const CyberlaneHudPaint::FSurface& Surface, FVector2D TopLeft) const {
  using namespace CyberlaneHudPaint;
  using namespace Scoreboard;
  const FCyberlaneUiStyle& Style = Surface.Style();
  const FCyberlaneUiScale& Scale = Surface.Scale();
  const float U = Scale.Unit;
  const float Hair = Surface.Hair();
  const int32 Base = Surface.Layer;
  const FSlateFontInfo HeadFont = Style.Mono(Scale.Micro, 650, HeadTracking);
  const FSlateFontInfo NumberFont = Style.Mono(Scale.Text, 650);
  const float X0 = TopLeft.X;
  float Y = TopLeft.Y;
  int32 RowIndex = 0;
  for (int32 Team = 0; Team < 2; ++Team) {
    const FLinearColor TeamColour = Style.TeamColour(Teams[Team]);
    float TableHeight = HeadHeight + 2.f;
    for (int32 Index = 0; Index < RowCounts[Team]; ++Index) TableHeight += Rows[RowIndex + Index].Height;
    const FSlateRect Table(X0, Y, X0 + TableWidth, Y + TableHeight);
    Surface.Layer = Base;
    Fill(Surface, Table, Style.HudInset);
    const FSlateRect Head(X0 + TeamEdge, Y + 1.f, X0 + TableWidth - 1.f, Y + 1.f + HeadHeight);
    Gradient(Surface, Head, Style.TerminalCell);
    Surface.Lift();
    float RowTop = Head.Bottom;
    for (int32 Index = 0; Index < RowCounts[Team]; ++Index) {
      const FRow& Row = Rows[RowIndex + Index];
      const FSlateRect Ground(Head.Left, RowTop + 1.f, Head.Right, RowTop + Row.Height);
      if (Row.bOwn) {
        const float Split = Ground.Left + (Ground.Right - Ground.Left) * OwnBlendTo;
        Blend(Surface, FSlateRect(Ground.Left, Ground.Top, Split, Ground.Bottom), FCyberlaneUiStyle::Mix(TeamColour, OwnTint, Style.HudSurface), Style.HudRaised);
        Fill(Surface, FSlateRect(Split, Ground.Top, Ground.Right, Ground.Bottom), Style.HudRaised);
      } else if (Index % 2 == 1) {
        Fill(Surface, Ground, Style.HudSurface);
      }
      Fill(Surface, FSlateRect(Head.Left, RowTop, Head.Right, RowTop + Hair), Style.HudBorderSoft);
      RowTop += Row.Height;
    }
    Border(Surface, Table, Style.TerminalSeam);
    Fill(Surface, FSlateRect(Table.Left, Table.Top, Table.Left + TeamEdge, Table.Bottom), TeamColour);
    Surface.Lift();

    // The head's texts, then each row's cells.
    const float HeadMiddle = (Head.Top + Head.Bottom) * 0.5f;
    Text(Surface, FVector2D(X0 + Columns[0] + PadX, HeadMiddle), *TeamNames[Team], FInk(HeadFont, TeamColour), EAlign::Start, EAlign::Centre);
    // A number column's head ends where its numbers end ("K" stood over the tens of a two-digit score).
    for (int32 Column = 1; Column < ColumnCount; ++Column) {
      const bool bNumbers = Column < ColumnCount - 1;
      Text(Surface, FVector2D(bNumbers ? X0 + Columns[Column + 1] - PadX : X0 + Columns[Column] + PadX, HeadMiddle), Heads[Column], FInk(HeadFont, Style.HudInkSoft),
           bNumbers ? EAlign::End : EAlign::Start, EAlign::Centre);
    }
    RowTop = Head.Bottom;
    for (int32 Index = 0; Index < RowCounts[Team]; ++Index, ++RowIndex) {
      const FRow& Row = Rows[RowIndex];
      const float Middle = RowTop + 1.f + (Row.Height - 1.f) * 0.5f;
      const float Side = FaceSide * U;
      float NameLeft = X0 + Columns[0] + PadX;
      if (Row.Face.Index != INDEX_NONE) {
        const FSlateRect Face(NameLeft, Middle - Side * 0.5f, NameLeft + Side, Middle + Side * 0.5f);
        Portrait(Surface, Face, Row.Face, true);
        Border(Surface, Face.ExtendBy(Hair), Style.TerminalSeam);
        NameLeft = Face.Right + FaceGap;
      }
      // The name, and under it the figure's: two "tank bot" rows differ by more than a face.
      const float NameHigh = Scale.Text * NameLine, FigureHigh = Row.FigureName.IsEmpty() ? 0.f : Scale.Micro * FigureLine;
      const float WordsTop = Middle - (NameHigh + FigureHigh) * 0.5f;
      const float NameRight = X0 + Columns[1] - PadX;
      TextIn(Surface, FSlateRect(NameLeft, WordsTop, NameRight, WordsTop + NameHigh), *Row.Name, FInk(Style.Text(Scale.Text, 700), Style.CInk));
      if (!Row.FigureName.IsEmpty()) {
        TextIn(Surface, FSlateRect(NameLeft, WordsTop + NameHigh, NameRight, WordsTop + NameHigh + FigureHigh), Row.FigureName, FInk(HeadFont, Style.HudInkSoft));
      }
      for (int32 Column = 0; Column < 6; ++Column) {
        const FString& Cell = Column < ScoreColumns ? Row.Scores[Column] : OrDash(Column == 4 ? *Row.Credits : *Row.Price);
        // What the viewer does not know is a soft dash: a gold one read as a value.
        const FLinearColor& Ink = Cell == Dash ? Style.HudInkSoft : Column == 4 ? Style.CGold : Style.CInk;
        Text(Surface, FVector2D(X0 + Columns[Column + 2] - PadX, Middle), Cell, FInk(NumberFont, Ink), EAlign::End, EAlign::Centre);
      }
      const FVector2D Build(X0 + Columns[7] + PadX, RowTop + 1.f + PadY + Row.BuildDown);
      const float MicroLine = Scale.Micro * BodyLine, LineHeight = BuildLine;
      if (!Row.Augments.IsEmpty()) {
        Text(Surface, Build + FVector2D(0.0, MicroLine * 0.5), *Row.Augments, FInk(Style.Text(Scale.Micro), Style.HudInkSoft), EAlign::Start, EAlign::Centre);
      } else if (Row.Programs.IsEmpty()) {
        // Nothing bought: the dash of the number columns, on their line.
        Text(Surface, FVector2D(Build.X, Middle), Dash, FInk(NumberFont, Style.HudInkSoft), EAlign::Start, EAlign::Centre);
      }
      for (const FProgram& Program : Row.Programs) {
        const FVector2D At = Build + Program.At;
        const float IconSide = ProgramIcon * U;
        const FSlateRect IconBox(At.X, At.Y + (LineHeight - IconSide) * 0.5f, At.X + IconSide, At.Y + (LineHeight + IconSide) * 0.5f);
        Fill(Surface, IconBox, Style.HudRaised);
        Surface.Lift();
        Tile(Surface, IconBox, Program.Tile);
        Surface.Layer -= 1;
        Text(Surface, FVector2D(IconBox.Right + ProgramGap, At.Y + LineHeight * 0.5f), *Program.Name, FInk(Style.Text(Scale.Text, 650), Style.CInk), EAlign::Start,
             EAlign::Centre);
      }
      RowTop += Row.Height;
    }
    Y = Table.Bottom + TableGap * U;
  }
  Surface.Layer = Base;
}

int32 FCyberlaneScoreTables::TipAt(FVector2D TopLeft, FVector2D Point, FString& OutText) const {
  const float X = static_cast<float>(Point.X - TopLeft.X);
  for (int32 RowIndex = 0; RowIndex < Rows.Num(); ++RowIndex) {
    const FRow& Row = Rows[RowIndex];
    const float RowTop = static_cast<float>(TopLeft.Y) + Row.Top;
    if (Point.Y < RowTop || Point.Y >= RowTop + Row.Height) continue;
    if (Row.bNameCut && X >= Columns[0] && X < Columns[1]) {
      OutText = *Row.Name;
      return RowIndex * 64 + 1;
    }
    const FVector2D Build(Columns[7] + PadX, RowTop + 1.f + PadY + Row.BuildDown);
    for (int32 Index = 0; Index < Row.Programs.Num(); ++Index) {
      const FProgram& Program = Row.Programs[Index];
      const FVector2D At = Build + Program.At;
      if (X >= At.X && X < At.X + Program.Wide && Point.Y >= At.Y && Point.Y < At.Y + BuildLine && !Program.Tip.IsEmpty()) {
        // The tooltip stands over its Program's line: it begins with the name.
        OutText = *Program.Name + TEXT("\n") + *Program.Tip;
        return RowIndex * 64 + 2 + Index;
      }
    }
    return 0;
  }
  return 0;
}

void FCyberlaneScoreTables::FollowTip(SWidget& Element, const CyberlaneHudDialog::FPointer& Pointer, const FSlateRect& View, FVector2D TopLeft) {
  FString Words;
  const int32 Target = Pointer.Over(View) ? TipAt(TopLeft, Pointer.At, Words) : 0;
  if (Target != TipTarget) {
    // Another thing under the pointer: no text for this frame, so that the tooltip hides and waits anew.
    TipTarget = Target;
    bTipDue = Target != 0;
    CyberlaneTooltip::SetText(Element, FText::GetEmpty());
  } else if (bTipDue) {
    bTipDue = false;
    CyberlaneTooltip::SetText(Element, FText::FromString(Words));
  }
}

CYBERLANE_REGISTER(Screen, Scoreboard) {
  Registry.Add(TEXT("Scoreboard"), CyberlaneHud::Entry<Scoreboard::SElement>(15, &Scoreboard::Shown));
}
