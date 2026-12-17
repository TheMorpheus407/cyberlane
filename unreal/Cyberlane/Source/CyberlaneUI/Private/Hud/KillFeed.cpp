// The takedown lines under the tools at the top right. Design: docs/unreal/modules/ui/hud.md, section KillFeed.cpp.
// Browser reference: game/hud/feedback.ts:69-91, ui/hud.css:194-204. Which lines live and for how long is the view's.
#include "HudElement.h"
#include "TransientLayout.h"

namespace KillFeed {

using namespace CyberlaneHudPaint;

// hud.css:194-204, plain pixels unless said.
constexpr int32 MostRows = 4;
constexpr float RowGap = 4.f;
constexpr float PartGap = 6.f;
constexpr float PadX = 7.f, PadY = 4.f;
constexpr float TeamEdge = 2.f;
constexpr float FaceUnits = 17.f;
constexpr float FaceGap = 4.f;
constexpr float CrossSide = 11.f;
constexpr float BodyLine = 1.4f;
/** A name keeps at least this much of the row when it must be cut. */
constexpr float LeastName = 24.f;

struct FPerson {
  FCyberlaneHudText Name, Figure;
  CyberlanePortrait::FArt Face;
  bool bFace = false;
  cl::view::Team Team = cl::view::Team::Neutral;
  float Width = 0.f;
};

struct FRow {
  FPerson Attacker, Victim;
  FString Assists;
  int32 AssistCount = -1;
  float AssistWidth = 0.f;
  float Width = 0.f;
  /** How much the two names give up together so that the row fits the feed's width. */
  float Cut = 0.f;
};

class SElement final : public SCyberlaneHudElement {
public:
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext) {
    SCyberlaneHudElement::Construct(InArgs, InContext);
    Cross = CyberlaneIcon::Find(ECyberlaneIconFamily::Line, FStringView(TEXT("close")));
  }

  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    const FCyberlaneUiScale& Scale = InContext.Scale;
    FCyberlaneTransientLayout& Layout = FCyberlaneTransientLayout::Of(InContext);
    const float Limit = Layout.MaxWidth(InContext, ECyberlaneTransient::KillFeed);
    const FSlateFontInfo Font = InContext.Style->Text(Scale.Text, 650);
    const float Face = FaceUnits * Scale.Unit;
    OwnTeam = Frame.self.team;
    Rows.SetNum(FMath::Min(static_cast<int32>(Frame.hud.killFeed.size()), MostRows), EAllowShrinking::No);
    float Widest = 0.f;
    for (int32 Index = 0; Index < Rows.Num(); ++Index) {
      const cl::view::KillLine& Line = Frame.hud.killFeed[Index];
      FRow& Row = Rows[Index];
      auto TakeName = [&](FPerson& Into, const cl::view::FeedName& From) {
        const bool bChanged = Into.Name.Set(From.name);
        if (Into.Figure.Set(From.figure)) Into.Face = CyberlanePortrait::Find(From.figure);
        Into.bFace = !From.figure.empty();
        Into.Team = RelationTeam(From.relation, OwnTeam);
        if (bChanged || Into.Width <= 0.f) Into.Width = Measure(Font, *Into.Name, PaintedScale()).X;
        return (Into.bFace ? Face + FaceGap : 0.f) + Into.Width;
      };
      float Width = PadX * 2.f + TeamEdge + 1.f + TakeName(Row.Attacker, Line.attacker) + PartGap + CrossSide + PartGap + TakeName(Row.Victim, Line.victim);
      const int32 Assists = static_cast<int32>(Line.assists.size());
      if (Assists != Row.AssistCount) {
        Row.AssistCount = Assists;
        Row.Assists = Assists > 0 ? FString::Printf(TEXT("+%d"), Assists) : FString();
        Row.AssistWidth = Assists > 0 ? Measure(Font, Row.Assists, PaintedScale()).X : 0.f;
      }
      if (Assists > 0) Width += PartGap + Row.AssistWidth;
      Row.Cut = FMath::Max(0.f, Width - Limit);
      Row.Width = FMath::Min(Width, Limit);
      Widest = FMath::Max(Widest, Row.Width);
    }
    RowHeight = FMath::Max(Face, Scale.Text * BodyLine) + PadY * 2.f + 2.f;
    const FVector2D Size(Widest, Rows.Num() * RowHeight + FMath::Max(0, Rows.Num() - 1) * RowGap);
    const FCyberlaneTransientBox Place = Layout.Report(InContext, ECyberlaneTransient::KillFeed, !Rows.IsEmpty(), Size);
    Box = Place.bShown ? Place.Box : FSlateRect(0.f, 0.f, 0.f, 0.f);
  }

private:
  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const FCyberlaneUiScale& Scale = Canvas.Scale();
    const float Width = Box.Right - Box.Left;
    const float Face = FaceUnits * Scale.Unit;
    const FSlateFontInfo Font = Style.Text(Scale.Text, 650);
    const int32 Base = Canvas.Layer;
    int32 Highest = Base;
    float Top = 0.f;
    for (const FRow& Row : Rows) {
      // Rows are aligned to the right; the newest is the view's first.
      const FSlateRect Chip(Width - Row.Width, Top, Width, Top + RowHeight);
      Canvas.Layer = Base;
      Frame(Canvas, Chip);
      const cl::view::Team EdgeTeam = Row.Victim.Team == cl::view::Team::Neutral ? OwnTeam : Row.Victim.Team;
      Fill(Canvas, FSlateRect(Chip.Right - Canvas.Hair(TeamEdge), Chip.Top, Chip.Right, Chip.Bottom), Style.TeamColour(EdgeTeam));
      Canvas.Lift();
      const float Middle = (Chip.Top + Chip.Bottom) * 0.5f;
      float X = Chip.Left + 1.f + PadX;
      // Both names give up the same share when the row is too wide.
      const float Names = Row.Attacker.Width + Row.Victim.Width;
      auto DrawName = [&](const FPerson& Name) {
        if (Name.bFace) {
          const FSlateRect Cell(X, Middle - Face * 0.5f, X + Face, Middle + Face * 0.5f);
          Fill(Canvas, Cell, Style.HudRaised);
          Portrait(Canvas, Cell, Name.Face, false);
          X += Face + FaceGap;
        }
        const float Room = Names > 0.f ? FMath::Max(LeastName, Name.Width - Row.Cut * Name.Width / Names) : Name.Width;
        const FLinearColor Colour = Name.Team == cl::view::Team::Neutral ? Style.HudInkSoft : Style.TeamColour(Name.Team);
        TextIn(Canvas, FSlateRect(X, Chip.Top, X + FMath::Min(Room, Name.Width) + 0.5f, Chip.Bottom), *Name.Name, FInk(Font, Colour), EAlign::Start, Row.Cut > 0.f);
        X += FMath::Min(Room, Name.Width);
      };
      DrawName(Row.Attacker);
      X += PartGap;
      Icon(Canvas, FSlateRect(X, Middle - CrossSide * 0.5f, X + CrossSide, Middle + CrossSide * 0.5f), Cross, Style.HudInkSoft);
      X += CrossSide + PartGap;
      DrawName(Row.Victim);
      if (!Row.Assists.IsEmpty()) Text(Canvas, FVector2D(X + PartGap, Middle), Row.Assists, FInk(Font, Style.HudInkSoft), EAlign::Start, EAlign::Centre);
      Highest = FMath::Max(Highest, Canvas.Layer);
      Top += RowHeight + RowGap;
    }
    Canvas.Layer = Highest;
  }

  TArray<FRow> Rows;
  CyberlaneIcon::FGlyph Cross;
  cl::view::Team OwnTeam = cl::view::Team::A;
  float RowHeight = 0.f;
};

}  // namespace KillFeed

CYBERLANE_REGISTER(Screen, KillFeed) {
  Registry.Add(TEXT("KillFeed"), CyberlaneHud::Entry<KillFeed::SElement>(11, &CyberlaneHud::InMatch));
}
