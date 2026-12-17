// The row of camp buff badges and status glyphs just above a unit's bar. Design: docs/unreal/modules/ui/hud.md,
// section StatusRows.cpp. Browser reference: game/statusMarks.ts:241-345, ui/hud-status.css, game/programFx.ts:204-226.
#include "BarMetrics.h"
#include "HudElement.h"
#include "PlateLayout.h"

namespace StatusRows {

using namespace CyberlaneHudPaint;

// hud-status.css, in units of ws unless said.
constexpr float Gap = 2.f;
constexpr float GlyphBox = 16.f;
constexpr float GlyphShare = 0.76f;
constexpr float Badge = 22.f;
constexpr float BadgeGlyphShare = 0.62f;
/** The badge's inner disc reaches this share of its radius; the ring is what lies outside it. */
constexpr float BadgeDisc = 0.76f;
constexpr float RingRest = 0.2f;
constexpr float HiddenDash = 2.f;  // px
/** Metres over the row's height table: the row's bottom. */
constexpr float OverBar = 0.22f;
/** A stun's glyph turns once in this many seconds. */
constexpr double SpinSeconds = 1.1;
/** A badge with less than this share of its time left blinks: the second half of each period at the low opacity. */
constexpr float LowShare = 0.12f;
constexpr double BlinkSeconds = 0.5;
constexpr float BlinkOpacity = 0.35f;
/** The hostile backing has no token of the style (hud.md gives the two values for this element). */
const FLinearColor HostileGround = FCyberlaneUiStyle::Hex(TEXT("#5e1020"));
const FLinearColor HostileInk = FCyberlaneUiStyle::Hex(TEXT("#ffe3e5"));
/** Among the world marks (layer 0 to 9): over the bars, under the name tags. */
constexpr int32 Layer = 1;
constexpr int32 MostMarks = 12;

// The row's height over the ground per kind (programFx.ts:42): not the bars' table (ranged and siege Drones differ).
constexpr float OperativeHeight = 2.35f, MeleeHeight = 1.15f, RangedHeight = 1.35f, SiegeHeight = 1.65f, MechHeight = 4.75f;
constexpr float NeutralHeight = 1.7f, WreckerHeight = 5.75f, OtherHeight = 1.5f;

float HeightOf(const cl::view::Entity& Entity) {
  using cl::view::EntityKind;
  if (Entity.kind == EntityKind::Operative) return OperativeHeight * CyberlaneHudBars::ChassisSize(Entity) + CyberlaneHudBars::Lift(Entity.subtype);
  if (Entity.kind == EntityKind::Neutral) return Entity.subtype == "wrecker" ? WreckerHeight : NeutralHeight;
  if (Entity.subtype == "wrecker") return MechHeight;
  if (Entity.subtype == "ranged") return RangedHeight;
  if (Entity.subtype == "siege") return SiegeHeight;
  if (Entity.subtype == "melee" || Entity.subtype.empty()) return MeleeHeight;
  return OtherHeight;
}

struct FMark {
  CyberlaneIcon::FGlyph Glyph;
  /** A camp buff's badge: the share of its time that is left; negative for a status glyph. */
  float Left = -1.f;
  bool bHostile = false;
  bool bHidden = false;
};

struct FRow {
  /** The row's bottom centre on the viewport, the plate's offset added. */
  FVector2D Bottom = FVector2D::ZeroVector;
  int32 First = 0, Count = 0;
};

class SElement final : public SCyberlaneHudElement {
public:
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext) {
    SCyberlaneHudElement::Construct(InArgs, InContext);
    Hidden = CyberlaneIcon::Find(ECyberlaneIconFamily::Status, FStringView(TEXT("hidden")));
  }

  virtual void Take(const FCyberlaneUiContext& InContext) override {
    using cl::view::EntityKind;
    const cl::view::Frame& Frame = *InContext.Frame;
    TakeViewport(InContext);
    Now = Frame.now;
    Rows.Reset();
    Marks.Reset();
    const FCyberlanePlateLayout& Plates = FCyberlanePlateLayout::Of(InContext);
    for (const cl::view::Entity& Entity : Frame.entities) {
      if (Entity.kind != EntityKind::Operative && Entity.kind != EntityKind::Drone && Entity.kind != EntityKind::Neutral) continue;
      const bool bOperative = Entity.kind == EntityKind::Operative;
      const bool bOwn = Entity.id == Frame.self.entity;
      if (bOwn && !Frame.self.alive) continue;
      const int32 First = Marks.Num();
      // Buff badges first, then `hidden`, then each status kind once in the view's order; shields are the bubble around the body.
      if (bOperative) {
        for (const cl::view::CampBuff& Buff : Entity.buffs) {
          if (Marks.Num() - First >= MostMarks) break;
          Marks.Add({CyberlaneIcon::Find(ECyberlaneIconFamily::Buff, Buff.name), FMath::Clamp(Buff.left, 0.f, 1.f), false, false});
        }
      }
      const bool bConcealed = bOperative && Entity.hidden;
      if (bConcealed) Marks.Add({Hidden, -1.f, false, true});
      // The own Operative's statuses are not repeated over its bar.
      if (!bOwn) {
        for (const cl::view::Status& Status : Entity.statuses) {
          if (Status.kind == cl::view::StatusKind::Shield || Marks.Num() - First >= MostMarks) continue;
          const CyberlaneIcon::FGlyph Glyph =
              Status.rules.empty() ? CyberlaneIcon::FindStatus(Status.kind) : CyberlaneIcon::Find(ECyberlaneIconFamily::Status, Status.rules);
          bool bListed = false;
          for (int32 Index = First; Index < Marks.Num() && !bListed; ++Index) bListed = Marks[Index].Left < 0.f && Marks[Index].Glyph == Glyph;
          if (!bListed) Marks.Add({Glyph, -1.f, Status.hostile, false});
        }
      }
      if (Marks.Num() == First) continue;
      const FCyberlanePlate* Plate = Plates.PlateOf(false, Entity.id);
      FVector2D Screen;
      if (!Plate || !InContext.ScreenOf(Entity.pos.x, HeightOf(Entity) + OverBar, Entity.pos.y, Screen)) {
        Marks.SetNum(First, EAllowShrinking::No);
        continue;
      }
      Rows.Add({Screen + Plate->Offset, First, Marks.Num() - First});
    }
  }

private:
  virtual void Draw(const FSurface& Canvas) const override {
    if (Rows.IsEmpty()) return;
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const float Ws = Canvas.Scale().WorldScale;
    const float Spin = static_cast<float>(FMath::Fmod(Now, SpinSeconds) / SpinSeconds);
    const bool bBlinkLow = FMath::Fmod(Now, BlinkSeconds) >= BlinkSeconds * 0.5;
    const float RowHeight = Badge * Ws;
    const FSurface Above{Canvas.Out, Canvas.Layer + 1, Canvas.Geometry, Canvas.Context, Canvas.Opacity};
    FMesh Grounds(Canvas);
    for (const FRow& Row : Rows) {
      float Width = Gap * Ws * (Row.Count - 1);
      for (int32 Index = Row.First; Index < Row.First + Row.Count; ++Index) Width += (Marks[Index].Left >= 0.f ? Badge : GlyphBox) * Ws;
      float X = Row.Bottom.X - Width * 0.5f;
      // Items are centred on the row's middle line; the row is as high as its tallest item.
      bool bHasBadge = false;
      for (int32 Index = Row.First; Index < Row.First + Row.Count; ++Index) bHasBadge |= Marks[Index].Left >= 0.f;
      const float Middle = Row.Bottom.Y - (bHasBadge ? RowHeight : GlyphBox * Ws) * 0.5f;
      for (int32 Index = Row.First; Index < Row.First + Row.Count; ++Index) {
        const FMark& Mark = Marks[Index];
        if (Mark.Left >= 0.f) {
          const float Side = Badge * Ws, Radius = Side * 0.5f;
          const FVector2D Centre(X + Radius, Middle);
          const float Opacity = Mark.Left < LowShare && bBlinkLow ? BlinkOpacity : 1.f;
          const FLinearColor Accent = Style.CAccent.CopyWithNewOpacity(Opacity);
          Grounds.Disc(Centre, Radius, Style.HudSurface.CopyWithNewOpacity(Opacity), 0.f);
          Grounds.Disc(Centre, Radius, Accent, Radius * BadgeDisc, 0.f, Mark.Left);
          Grounds.Disc(Centre, Radius, Style.NeutralHologram.CopyWithNewOpacity(RingRest * Opacity), Radius * BadgeDisc, Mark.Left, 1.f - Mark.Left);
          const float Half = Side * BadgeGlyphShare * 0.5f;
          Icon(Above, FSlateRect(Centre.X - Half, Centre.Y - Half, Centre.X + Half, Centre.Y + Half), Mark.Glyph, Accent);
          X += Side + Gap * Ws;
          continue;
        }
        const float Side = GlyphBox * Ws;
        const FSlateRect Cell(X, Middle - Side * 0.5f, X + Side, Middle + Side * 0.5f);
        const float Hair = Canvas.Hair();
        Grounds.Quad(Cell, Mark.bHostile ? HostileGround : Style.HudSurface);
        if (Mark.bHidden) {
          DashedBorder(Above, Cell, Style.CConcealLine, HiddenDash);
        } else {
          const FLinearColor Line = Mark.bHostile ? Style.CBad : Style.HudBorder;
          Grounds.Quad(FSlateRect(Cell.Left, Cell.Top, Cell.Right, Cell.Top + Hair), Line);
          Grounds.Quad(FSlateRect(Cell.Left, Cell.Bottom - Hair, Cell.Right, Cell.Bottom), Line);
          Grounds.Quad(FSlateRect(Cell.Left, Cell.Top + Hair, Cell.Left + Hair, Cell.Bottom - Hair), Line);
          Grounds.Quad(FSlateRect(Cell.Right - Hair, Cell.Top + Hair, Cell.Right, Cell.Bottom - Hair), Line);
        }
        const float Inset = Side * (1.f - GlyphShare) * 0.5f;
        Icon(Above, Cell.InsetBy(Inset), Mark.Glyph, Mark.bHidden ? Style.CConceal : Mark.bHostile ? HostileInk : Style.CInk,
             CyberlaneIcon::Spins(Mark.Glyph) ? Spin : 0.f);
        X += Side + Gap * Ws;
      }
    }
    Grounds.Draw();
    Canvas.Layer += 1;
  }

  TArray<FRow> Rows;
  TArray<FMark> Marks;
  CyberlaneIcon::FGlyph Hidden;
  double Now = 0.0;
};

}  // namespace StatusRows

CYBERLANE_REGISTER(Screen, StatusRows) {
  Registry.Add(TEXT("StatusRows"), CyberlaneHud::Entry<StatusRows::SElement>(StatusRows::Layer, &CyberlaneHud::InMatch));
}
