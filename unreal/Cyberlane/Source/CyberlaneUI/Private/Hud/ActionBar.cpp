// The bar at the bottom centre: its head line, the twelve Program slots of the shown layer in two groups of six, and
// the Uplink's slot. Design: docs/unreal/modules/ui/hud.md, section ActionBar.cpp. Browser reference:
// game/hud/programBar.ts:137-235, ui/hud-programs.css:1-22.
#include "ActionBar.h"

#include "HudElement.h"
#include "ProgramSlot.h"
#include "TransientLayout.h"

namespace ActionBar {

using namespace CyberlaneHudPaint;

// hud-programs.css, in HUD units unless said.
constexpr float SlotGap = 4.f;
constexpr float GroupGap = 7.f;
constexpr float PadTop = 6.f;
constexpr float HeadHeight = 14.f;
constexpr float HeadMargin = 6.f;
constexpr float HeadGap = 8.f;
constexpr float Bezel = 10.f;
constexpr float PassiveSide = 16.f;
constexpr float PassiveGap = 3.f;       // px
constexpr float PassivesShare = 0.48f;  // of the head's width
/** The frame's own border on both sides, px (the "+ 2 px" of the bar's width). */
constexpr float FrameBorders = 2.f;
constexpr int32 UplinkColumn = CyberlaneActionBar::Columns;

/** See CyberlaneActionBar::HoveredSlot. */
int32 Hovered = -1;

/** The left edge of a column's slot inside the bar. */
float ColumnLeft(const FCyberlaneUiScale& Scale, int32 Column) {
  const float Groups = Column >= UplinkColumn ? 2.f : Column >= CyberlaneActionBar::GroupSize ? 1.f : 0.f;
  return FrameBorders * 0.5f + Scale.Pad + Column * (Scale.Slot + SlotGap * Scale.Unit) + Groups * GroupGap * Scale.Unit;
}

float WidthOf(const FCyberlaneUiScale& Scale, bool bWithUplink) {
  const float U = Scale.Unit;
  const float Width = CyberlaneActionBar::Columns * Scale.Slot + (CyberlaneActionBar::Columns - 1) * SlotGap * U + GroupGap * U + 2.f * Scale.Pad + FrameBorders;
  return bWithUplink ? Width + Scale.Slot + (SlotGap + GroupGap) * U : Width;
}

float HeightOf(const FCyberlaneUiScale& Scale) {
  return (PadTop + HeadHeight + HeadMargin) * Scale.Unit + Scale.Slot + Scale.Pad + FrameBorders;
}

class SElement final : public SCyberlaneHudElement {
public:
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext) {
    SCyberlaneHudElement::Construct(InArgs, InContext);
    // The slots take the pointer; what lies between them lets it through to the field.
    SetVisibility(EVisibility::Visible);
  }

  virtual ~SElement() override { Hovered = -1; }

  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    const cl::view::Hud& Hud = Frame.hud;
    const int32 First = Hud.shifted ? CyberlaneActionBar::Columns : 0;
    const cl::view::ProgramSlot* Shown[CyberlaneActionBar::Columns + 1] = {};
    for (const cl::view::ProgramSlot& Slot : Frame.self.programs) {
      if (Slot.uplink) {
        Shown[UplinkColumn] = &Slot;
      } else if (Slot.slot >= First && Slot.slot < First + CyberlaneActionBar::Columns) {
        Shown[Slot.slot - First] = &Slot;
      }
    }
    bUplink = Shown[UplinkColumn] != nullptr;
    for (int32 Column = 0; Column <= UplinkColumn; ++Column) Slots[Column].Take(Shown[Column], Frame);
    Overclock.Set(Hud.overclock);
    Layer.Set(Hud.layerHint);
    bShifted = Hud.shifted;
    Passives.SetNum(static_cast<int32>(Hud.passives.size()), EAllowShrinking::No);
    for (int32 Index = 0; Index < Passives.Num(); ++Index) {
      FPassive& Passive = Passives[Index];
      const bool bIcon = Passive.Icon.Set(Hud.passives[Index].icon);
      if (Passive.Tint.Set(Hud.passives[Index].tint) || bIcon) Passive.Tile = CyberlaneProgramIcon::Find(Hud.passives[Index].icon, Hud.passives[Index].tint);
    }
    Box = CyberlaneActionBar::BoxOf(InContext, bUplink);
    FCyberlaneTransientLayout::Of(InContext).ReportFixed(ECyberlaneFixedPanel::ActionBar, Box);
    const int32 Column = IsHovered() ? PointedColumn : INDEX_NONE;
    Hovered = Column != INDEX_NONE && Slots[Column].IsFilled() ? Slots[Column].Index() : -1;
  }

private:
  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const FCyberlaneUiScale& Scale = Canvas.Scale();
    const float U = Scale.Unit;
    const float Width = Box.Right - Box.Left;
    Frame(Canvas, FSlateRect(0.f, 0.f, Width, Box.Bottom - Box.Top), Bezel * U);

    // The head: the label at the left; overclock line, layer line and passives at the right, in that order.
    const FSlateRect Head(FrameBorders * 0.5f + Scale.Pad, FrameBorders * 0.5f + PadTop * U, Width - FrameBorders * 0.5f - Scale.Pad,
                          FrameBorders * 0.5f + (PadTop + HeadHeight) * U);
    const float Middle = (Head.Top + Head.Bottom) * 0.5f;
    static const FString Title(TEXT("PROGRAMS"));
    Text(Canvas, FVector2D(Head.Left, Middle), Title, FInk(Style.HudLabel(Scale.Micro), Style.HudInkSoft), EAlign::Start, EAlign::Centre);
    float Right = Head.Right;
    if (!Passives.IsEmpty()) {
      const float Side = PassiveSide * U;
      const float Room = (Head.Right - Head.Left) * PassivesShare;
      // As many as the head's share holds; the browser scrolled the rest sideways.
      const int32 Count = FMath::Min(Passives.Num(), FMath::Max(1, FMath::FloorToInt32((Room + PassiveGap) / (Side + PassiveGap))));
      float X = Right - Count * Side - (Count - 1) * PassiveGap;
      Right = X - HeadGap * U;
      for (int32 Index = 0; Index < Count; ++Index) {
        const FSlateRect Cell(X, Middle - Side * 0.5f, X + Side, Middle + Side * 0.5f);
        Tile(Canvas, Cell.InsetBy(Canvas.Hair()), Passives[Index].Tile);
        Border(Canvas, Cell, Style.HudBorder);
        X += Side + PassiveGap;
      }
    }
    const FSlateFontInfo Line = Style.Text(Scale.Micro, 650);
    if (!Layer.IsEmpty()) {
      Right = Text(Canvas, FVector2D(Right, Middle), *Layer, FInk(Line, bShifted ? Style.CAccent : Style.HudInkSoft), EAlign::End, EAlign::Centre).Left - HeadGap * U;
    }
    if (!Overclock.IsEmpty()) Text(Canvas, FVector2D(Right, Middle), *Overclock, FInk(Line, Style.CAccent), EAlign::End, EAlign::Centre);

    Canvas.Lift();
    const float Top = Head.Bottom + HeadMargin * U;
    for (int32 Column = 0; Column <= UplinkColumn; ++Column) {
      if (Column == UplinkColumn && !bUplink) break;
      const float Left = ColumnLeft(Scale, Column);
      Slots[Column].Draw(Canvas, FSlateRect(Left, Top, Left + Scale.Slot, Top + Scale.Slot), IsHovered() && Column == PointedColumn && Slots[Column].IsFilled());
    }
    Canvas.Layer += FCyberlaneProgramSlot::Layers;
  }

  /** The column whose slot holds the local point, or INDEX_NONE. */
  int32 ColumnAt(const FVector2D& Local) const {
    const FCyberlaneUiScale& Scale = Context->Scale;
    const float Top = FrameBorders * 0.5f + (PadTop + HeadHeight + HeadMargin) * Scale.Unit;
    if (Local.Y < Top || Local.Y >= Top + Scale.Slot) return INDEX_NONE;
    for (int32 Column = 0; Column <= UplinkColumn; ++Column) {
      if (Column == UplinkColumn && !bUplink) break;
      const float Left = ColumnLeft(Scale, Column);
      if (Local.X >= Left && Local.X < Left + Scale.Slot) return Column;
    }
    return INDEX_NONE;
  }

  virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override {
    PointedColumn = ColumnAt(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
    return FReply::Unhandled();
  }

  virtual void OnMouseLeave(const FPointerEvent& Event) override {
    SCyberlaneHudElement::OnMouseLeave(Event);
    PointedColumn = INDEX_NONE;
  }

  /** The left button on a filled slot is the slot's key going down (on the press, as the browser's pointerdown). */
  virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override {
    if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
    const int32 Column = ColumnAt(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
    if (Column == INDEX_NONE || !Slots[Column].IsFilled()) return FReply::Unhandled();
    Context->Send(cl::view::ProgramDown{Slots[Column].Index()});
    return FReply::Handled();
  }

  struct FPassive {
    FCyberlaneHudText Icon, Tint;
    CyberlaneProgramIcon::FTile Tile;
  };

  FCyberlaneProgramSlot Slots[CyberlaneActionBar::Columns + 1];
  FCyberlaneHudText Overclock, Layer;
  TArray<FPassive> Passives;
  int32 PointedColumn = INDEX_NONE;
  bool bUplink = false;
  bool bShifted = false;
};

}  // namespace ActionBar

FSlateRect CyberlaneActionBar::BoxOf(const FCyberlaneUiContext& Context, bool bWithUplink) {
  const float Width = ActionBar::WidthOf(Context.Scale, bWithUplink);
  const float Left = (static_cast<float>(Context.Viewport.X) - Width) * 0.5f;
  const float Bottom = static_cast<float>(Context.Viewport.Y) - Context.Scale.Edge;
  return FSlateRect(Left, Bottom - ActionBar::HeightOf(Context.Scale), Left + Width, Bottom);
}

float CyberlaneActionBar::SlotCentre(const FCyberlaneUiContext& Context, bool bWithUplink, int32 Column) {
  return BoxOf(Context, bWithUplink).Left + ActionBar::ColumnLeft(Context.Scale, Column) + Context.Scale.Slot * 0.5f;
}

int32 CyberlaneActionBar::HoveredSlot() {
  return ActionBar::Hovered;
}

CYBERLANE_REGISTER(Screen, ActionBar) {
  Registry.Add(TEXT("ActionBar"), CyberlaneHud::Entry<ActionBar::SElement>(10, &CyberlaneHud::InMatch));
}
