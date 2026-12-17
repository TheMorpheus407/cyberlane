// One framed line of the transient stacks: see TransientLine.h.
#include "TransientLine.h"

namespace TransientLine {
/** The HUD's body line height (the page's, components.css:8). */
constexpr float BodyLine = 1.4f;
/** The frame's own border on each side, px. */
constexpr float FrameBorder = 1.f;
}  // namespace TransientLine

FCyberlaneTransientLine::FCyberlaneTransientLine(const FCyberlaneTransientLineLook& InLook) : Look(InLook) {
  if (Look.Icon) Glyph = CyberlaneIcon::Find(ECyberlaneIconFamily::Line, FStringView(Look.Icon));
}

FSlateRect FCyberlaneTransientLine::Take(const FCyberlaneUiContext& Context, ECyberlaneTransient Item, cl::view::Text Text, float PixelScale) {
  using namespace TransientLine;
  FCyberlaneTransientLayout& Layout = FCyberlaneTransientLayout::Of(Context);
  const float TextSize = Context.Scale.Text;
  if (Line.Set(Text) || MeasuredAt != PixelScale * TextSize) {
    MeasuredAt = PixelScale * TextSize;
    TextWidth = CyberlaneHudPaint::Measure(Context.Style->Text(TextSize, Look.Weight), *Line, PixelScale).X;
  }
  const float Lead = Look.Icon ? Look.IconSide + Look.IconGap : 0.f;
  Size.X = FMath::Min(TextWidth + Lead + (Look.PadX + FrameBorder) * 2.f, Layout.MaxWidth(Context, Item));
  Size.Y = TextSize * BodyLine + (Look.PadY + FrameBorder) * 2.f;
  const FCyberlaneTransientBox Place = Layout.Report(Context, Item, !Line.IsEmpty(), Size);
  return Place.bShown ? Place.Box : FSlateRect(0.f, 0.f, 0.f, 0.f);
}

void FCyberlaneTransientLine::Draw(const CyberlaneHudPaint::FSurface& Canvas, const FLinearColor& Ink, const FLinearColor& SideColour,
                                   const FLinearColor& IconColour) const {
  using namespace CyberlaneHudPaint;
  using namespace TransientLine;
  // The box is the layout's: it may be narrower than the line wants, then the text is cut.
  const FVector2D Local = Canvas.Geometry.GetLocalSize();
  const FSlateRect Chip(0.f, 0.f, Local.X, Local.Y);
  Frame(Canvas, Chip);
  const float Hair = Canvas.Hair();
  if (Look.Side == FCyberlaneTransientLineLook::ESide::Bottom) {
    Fill(Canvas, FSlateRect(Chip.Left, Chip.Bottom - Hair, Chip.Right, Chip.Bottom), SideColour);
  } else {
    Fill(Canvas, FSlateRect(Chip.Left, Chip.Top, Chip.Left + Hair, Chip.Bottom), SideColour);
  }
  Canvas.Lift();
  float X = FrameBorder + Look.PadX;
  const float Middle = Chip.Bottom * 0.5f;
  if (Look.Icon) {
    Icon(Canvas, FSlateRect(X, Middle - Look.IconSide * 0.5f, X + Look.IconSide, Middle + Look.IconSide * 0.5f), Glyph, IconColour);
    X += Look.IconSide + Look.IconGap;
  }
  TextIn(Canvas, FSlateRect(X, Chip.Top, Chip.Right - FrameBorder - Look.PadX, Chip.Bottom), *Line, FInk(Canvas.Style().Text(Canvas.Scale().Text, Look.Weight), Ink));
}
