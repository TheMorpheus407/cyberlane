// One slot of the action bar: see ProgramSlot.h. Design: docs/unreal/modules/ui/hud.md, section ProgramSlot.cpp.
// Browser reference: game/hud/programBar.ts:6-135, game/hud/actionBarModel.ts:13-68, ui/hud-programs.css:23-70.
#include "ProgramSlot.h"

#include "client/view/frame.h"

namespace ProgramSlot {

using namespace CyberlaneHudPaint;

// hud-programs.css, in the order of the sheet's "Structure".
constexpr float IconInset = 0.02f;
constexpr float LockedIcon = 0.63f;
const FLinearColor SweepShade = FLinearColor(FColor(4, 6, 12)).CopyWithNewOpacity(0.72f);
constexpr float OverlayEdge = 3.f;      // key and charges from the slot's corner, px
constexpr float BandPad = 2.f;          // vertical padding of the lock, stage and cost bands, px
constexpr float CostSize = 8.f;         // HUD units
constexpr float CostOpacity = 0.86f;
constexpr float StageLift = 13.f;       // HUD units above the slot's bottom
constexpr float CountSizeUnits = 10.f;  // clamp(--t-small, 10 u, --t-body)
constexpr float CountPadX = 2.f, CountPadY = 1.f;
constexpr int32 CountLeastChars = 3;
constexpr float UplinkTint = 0.10f;
/** The Uplink's slot index in ProgramDown and ProgramUp (intents.h). */
constexpr int32 UplinkSlot = 24;
constexpr float EmptyShadeTo = 0.4f;

/** The short lock text of the slot's band; none for "no charge" and "already casting". */
const TCHAR* LockWord(cl::view::SlotLock Lock) {
  switch (Lock) {
    case cl::view::SlotLock::NoBandwidth: return TEXT("BW");
    case cl::view::SlotLock::NoEnergy: return TEXT("EN");
    case cl::view::SlotLock::NoIntegrity: return TEXT("HP");
    case cl::view::SlotLock::NoCredits: return TEXT("CR");
    case cl::view::SlotLock::Disabled: return TEXT("LOCK");
    case cl::view::SlotLock::OutOfRange: return TEXT("RANGE");
    case cl::view::SlotLock::None:
    case cl::view::SlotLock::NoCharge:
    case cl::view::SlotLock::Busy: break;
  }
  return TEXT("");
}

/** The clock wipe: the square's part from Clear x 360 degrees (clockwise from 12 o'clock) round to the full turn. */
void Sweep(const FSurface& Canvas, const FSlateRect& Square, float Clear) {
  const FVector2D Centre((Square.Left + Square.Right) * 0.5, (Square.Top + Square.Bottom) * 0.5);
  const double Half = (Square.Right - Square.Left) * 0.5;
  auto OnEdge = [&](float Turns) {
    const double Angle = Turns * UE_TWO_PI;
    const FVector2D Direction(FMath::Sin(Angle), -FMath::Cos(Angle));
    return Centre + Direction * (Half / FMath::Max(FMath::Abs(Direction.X), FMath::Abs(Direction.Y)));
  };
  FMesh Mesh(Canvas);
  const SlateIndex Hub = Mesh.Corner(Centre, SweepShade);
  SlateIndex Previous = Mesh.Corner(OnEdge(Clear), SweepShade);
  // The square's corners lie at the odd eighths of a turn; between two of them the rim is straight.
  for (int32 Eighth = 1; Eighth <= 9; Eighth += 2) {
    const float Turn = FMath::Min(Eighth / 8.f, 1.f);
    if (Turn <= Clear) continue;
    const SlateIndex Next = Mesh.Corner(OnEdge(Turn), SweepShade);
    Mesh.Triangle(Hub, Previous, Next);
    Previous = Next;
  }
  Mesh.Draw();
}

}  // namespace ProgramSlot

void FCyberlaneProgramSlot::Take(const cl::view::ProgramSlot* Slot, const cl::view::Frame& Frame) {
  using cl::view::SlotLock;
  if (!Slot) {
    bFilled = false;
    SlotIndex = -1;
    Key.Set(cl::view::Text());
    return;
  }
  bUplink = Slot->uplink;
  SlotIndex = bUplink ? ProgramSlot::UplinkSlot : Slot->slot;
  bFilled = !Slot->id.empty();
  // The binding's label without "Shift+" (the bar shows one layer at a time).
  static constexpr cl::view::Text ShiftPrefix = "Shift+";
  Key.Set(Slot->key.starts_with(ShiftPrefix) ? Slot->key.substr(ShiftPrefix.size()) : Slot->key);
  if (!bFilled) return;

  const bool bIcon = Icon.Set(Slot->icon);
  if (Tint.Set(Slot->tint) || bIcon) Tile = CyberlaneProgramIcon::Find(Slot->icon, Slot->tint);
  bLocked = !Slot->ready && Slot->lock != SlotLock::None;
  bNoCharge = Slot->lock == SlotLock::NoCharge;
  bRecast = Slot->stage > 0;
  bOn = Slot->on;
  const bool bAiming = Frame.self.aim.shown && Frame.self.aim.slot == Slot->slot && !bUplink;
  const bool bFlash = Slot->castAt > 0 && Frame.now >= Slot->castAt && Frame.now - Slot->castAt < FCyberlaneUiStyle::Get().SlotFlash;
  bLit = bAiming || bFlash;
  Recharge = Slot->charges < Slot->maxCharges ? FMath::Clamp(Slot->fill, 0.f, 1.f) : -1.f;
  ChargeTime.Set(Slot->chargeTime);
  Cost.Set(Slot->cost);
  LockText = bRecast ? TEXT("") : ProgramSlot::LockWord(Slot->lock);
  // The charges figure: with more than one charge or none, and not while the countdown shows.
  const int32 Count = (Slot->maxCharges > 1 || Slot->charges == 0) && ChargeTime.IsEmpty() ? Slot->charges : -1;
  if (Count != ShownCharges) {
    ShownCharges = Count;
    Charges = Count >= 0 ? FString::FromInt(Count) : FString();
  }
  if (bRecast) {
    // "<next>/<of> <t>s", t to a tenth; the line under it is the share of the stage's time that is left.
    const double Left = FMath::Max(0.0, Slot->stageEndsAt - Frame.now);
    const double Whole = Slot->stageEndsAt - Slot->stageStartedAt;
    StageLeft = Whole > 0 ? static_cast<float>(FMath::Clamp(Left / Whole, 0.0, 1.0)) : 0.f;
    const int32 Tenths = FMath::CeilToInt32(Left * 10.0);
    if (Slot->stage != ShownStage || Slot->stages != ShownStages || Tenths != ShownStageTenths) {
      ShownStage = Slot->stage;
      ShownStages = Slot->stages;
      ShownStageTenths = Tenths;
      Stage = FString::Printf(TEXT("%d/%d %d.%ds"), Slot->stage, Slot->stages, Tenths / 10, Tenths % 10);
    }
  }
}

void FCyberlaneProgramSlot::Draw(const CyberlaneHudPaint::FSurface& Canvas, const FSlateRect& Square, bool bHovered) const {
  using namespace CyberlaneHudPaint;
  using namespace ProgramSlot;
  const FCyberlaneUiStyle& Style = Canvas.Style();
  const FCyberlaneUiScale& Scale = Canvas.Scale();
  const float U = Scale.Unit;
  const float Hair = Canvas.Hair();
  const float Side = Square.Right - Square.Left;
  const int32 Base = Canvas.Layer;
  const FInk Overlay = FInk(Style.Mono(Scale.Micro, 650), Style.CInk).Shadowed(Style);

  if (!bFilled) {
    // Empty: the sunken cell, a seam border, the key in the soft ink.
    FMesh Mesh(Canvas);
    const FSlateRect Upper(Square.Left, Square.Top, Square.Right, Square.Top + Side * EmptyShadeTo);
    Mesh.Quad(Upper, Style.HudInset);
    Mesh.BlendQuad(FSlateRect(Square.Left, Upper.Bottom, Square.Right, Square.Bottom), Style.HudInset, Style.HudSurface, true);
    Mesh.Draw();
    Canvas.Lift();
    // The inner shadow from the top left: one darker hairline along the top and the left.
    Fill(Canvas, FSlateRect(Square.Left + Hair, Square.Top + Hair, Square.Right - Hair, Square.Top + Hair * 3.f), Style.CVoid.CopyWithNewOpacity(0.5f));
    Fill(Canvas, FSlateRect(Square.Left + Hair, Square.Top + Hair * 3.f, Square.Left + Hair * 2.f, Square.Bottom - Hair), Style.CVoid.CopyWithNewOpacity(0.5f));
    Border(Canvas, Square, Style.TerminalSeam);
    Canvas.Lift();
    FInk KeyInk = Overlay;
    KeyInk.Colour = Style.HudInkSoft;
    Text(Canvas, FVector2D(Square.Left + OverlayEdge, Square.Top + OverlayEdge), *Key, KeyInk);
    Canvas.Layer = Base;
    return;
  }

  // 1. Body.
  if (bUplink) {
    Fill(Canvas, Square, FCyberlaneUiStyle::Mix(Style.CAccent, UplinkTint, Style.HudInset));
  } else {
    Gradient(Canvas, Square, Style.TerminalCell);
  }
  Canvas.Lift();
  // 2. Icon, covering all but 2 % on every side.
  {
    const FSurface Dimmed{Canvas.Out, Canvas.Layer, Canvas.Geometry, Canvas.Context, Canvas.Opacity * (bLocked ? LockedIcon : 1.f)};
    CyberlaneHudPaint::Tile(Dimmed, Square.InsetBy(Side * IconInset), Tile);
  }
  Canvas.Lift();
  // 3. Recharge sweep.
  if (Recharge >= 0.f) Sweep(Canvas, Square, Recharge);
  Canvas.Lift();
  // The border over the picture: accent on all sides while hovered, aimed, flashing or in a recast; else by state below.
  const bool bAllAccent = bHovered || bLit || bRecast;
  const FLinearColor BottomLine = bAllAccent ? Style.CAccent : bOn ? Style.COk : bLocked ? Style.CAccentDim : Style.CAccent;
  const FLinearColor SideLine = bAllAccent ? Style.CAccent : Style.HudBorder;
  Fill(Canvas, FSlateRect(Square.Left + Hair, Square.Top + Hair, Square.Right - Hair, Square.Top + Hair * 2.f), Style.AlloyEdge);
  Border(Canvas, Square, FSides(SideLine, SideLine, BottomLine, SideLine));
  if (bLit) Border(Canvas, Square.InsetBy(Hair), Style.CAccent);
  Canvas.Lift();

  const float LineHeight = Scale.Micro;
  // 4. Lock text and 9. recast stage: bands across the slot.
  if (!LockText.IsEmpty()) {
    const float Half = LineHeight * 0.5f + BandPad;
    const float Middle = (Square.Top + Square.Bottom) * 0.5f;
    const FSlateRect Band(Square.Left + Hair, Middle - Half, Square.Right - Hair, Middle + Half);
    Fill(Canvas, Band, Style.HudInset);
    FInk Ink = Overlay;
    Ink.Colour = Style.CWarn;
    Canvas.Lift();
    TextIn(Canvas, Band, LockText, Ink, EAlign::Centre, false);
    Canvas.Layer -= 1;
  }
  if (bRecast) {
    const float Bottom = Square.Bottom - StageLift * U;
    const FSlateRect Band(Square.Left + Hair, Bottom - CostSize * U - BandPad * 2.f, Square.Right - Hair, Bottom);
    Fill(Canvas, Band, Style.HudInset);
    FInk Ink = Overlay;
    Ink.Font = Style.Mono(CostSize * U, 650);
    Canvas.Lift();
    Fill(Canvas, FSlateRect(Band.Left, Band.Bottom - Hair, Band.Left + (Band.Right - Band.Left) * StageLeft, Band.Bottom), Style.CAccent);
    TextIn(Canvas, Band, Stage, Ink, EAlign::Centre, false);
    Canvas.Layer -= 1;
  }
  // 8. Cost: a strip along the bottom.
  if (!Cost.IsEmpty()) {
    const FSlateRect Strip(Square.Left + Hair, Square.Bottom - Hair - CostSize * U - BandPad * 2.f, Square.Right - Hair, Square.Bottom - Hair);
    Fill(Canvas, Strip, Style.HudInset.CopyWithNewOpacity(CostOpacity));
    FInk Ink = Overlay;
    Ink.Font = Style.Mono(CostSize * U, 650);
    Ink.Colour = Style.HudInkSoft;
    Canvas.Lift();
    TextIn(Canvas, Strip.InsetBy(FMargin(1.f, 0.f)), *Cost, Ink, EAlign::Centre, true);
    Canvas.Layer -= 1;
  }
  Canvas.Lift();
  // 5. Key and 6. charges in the upper corners.
  Text(Canvas, FVector2D(Square.Left + OverlayEdge, Square.Top + OverlayEdge), *Key, Overlay);
  if (!Charges.IsEmpty()) {
    FInk Ink = Overlay;
    Ink.Colour = bNoCharge ? Style.CWarn : Style.CAccent;
    Text(Canvas, FVector2D(Square.Right - OverlayEdge, Square.Top + OverlayEdge), Charges, Ink, EAlign::End);
  }
  // 7. Charge countdown, centred on a scrim.
  if (!ChargeTime.IsEmpty()) {
    FInk Ink = Overlay;
    Ink.Font = Style.Mono(FCyberlaneUiScale::Clamp(Style.TSmall, CountSizeUnits * U, Style.TBody), 700);
    const FVector2D Size = Measure(Ink.Font, *ChargeTime, Canvas.PixelScale());
    const float Digit = Measure(Ink.Font, TEXT("0"), Canvas.PixelScale()).X;
    const float Width = FMath::Max(static_cast<float>(Size.X), Digit * CountLeastChars + Style.S1) + CountPadX * 2.f;
    const FVector2D Middle((Square.Left + Square.Right) * 0.5, (Square.Top + Square.Bottom) * 0.5);
    const float Half = Ink.Font.Size * (96.f / 72.f) * 0.5f + CountPadY;
    Fill(Canvas, FSlateRect(Middle.X - Width * 0.5f, Middle.Y - Half, Middle.X + Width * 0.5f, Middle.Y + Half), Style.HudScrim);
    Canvas.Lift();
    Text(Canvas, Middle, *ChargeTime, Ink, EAlign::Centre, EAlign::Centre);
  }
  Canvas.Layer = Base;
}
