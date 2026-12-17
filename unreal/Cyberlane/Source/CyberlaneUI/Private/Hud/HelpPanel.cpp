// The list of controls, opened by the "?" button of the tools. Design: docs/unreal/modules/ui/hud.md, section
// HelpPanel.cpp. Browser reference: game/hud/toolsPanel.ts:30-80, ui/hud-dialogs.css:121-127.
#include "HudDialog.h"

namespace HelpPanel {

using namespace CyberlaneHudPaint;

constexpr float TopUnits = 43.f;        // under the tools: Edge + 43 u
constexpr float WidthPx = 370.f, WidthVw = 31.f;
constexpr float ListPad = 11.f, RowGap = 6.f, ColumnGap = 10.f;  // px
constexpr float BodyLine = 1.4f;

struct FRow {
  FCyberlaneHudText Keys, Text;
  TArray<FString> Lines;
};

class SElement final : public SCyberlaneHudDialog {
public:
  virtual void Take(const FCyberlaneUiContext& InContext) override {
    if (!InContext.Open.bHelp) {
      Box = FSlateRect(0.f, 0.f, 0.f, 0.f);
      return;
    }
    const cl::view::List<cl::view::ControlHint> Controls = InContext.Frame->hud.controls;
    const FCyberlaneUiScale& Scale = InContext.Scale;
    const float Width = FMath::Min(WidthPx, Scale.Vw(WidthVw));
    bool bChanged = Rows.Num() != static_cast<int32>(Controls.size()) || Width != LaidWidth || Scale.Text != LaidText;
    Rows.SetNum(static_cast<int32>(Controls.size()));
    for (int32 Index = 0; Index < Rows.Num(); ++Index) {
      bChanged |= Rows[Index].Keys.Set(Controls[Index].keys);
      bChanged |= Rows[Index].Text.Set(Controls[Index].text);
    }
    if (bChanged) {
      // The keys' column is as wide as its widest entry; the texts wrap in the rest.
      LaidWidth = Width;
      LaidText = Scale.Text;
      const FCyberlaneUiStyle& Style = *InContext.Style;
      KeysWidth = 0.f;
      for (const FRow& Row : Rows) KeysWidth = FMath::Max(KeysWidth, static_cast<float>(Measure(Style.Mono(Scale.Text), *Row.Keys, PaintedScale()).X));
      const float TextWidth = FMath::Max(1.f, Width - ListPad * 2.f - 2.f - KeysWidth - ColumnGap);
      ListHeight = ListPad * 2.f;
      for (FRow& Row : Rows) {
        CyberlaneHudDialog::Wrap(Style.Text(Scale.Text), *Row.Text, TextWidth, PaintedScale(), Row.Lines);
        ListHeight += FMath::Max(1, Row.Lines.Num()) * Scale.Text * BodyLine;
      }
      ListHeight += FMath::Max(0, Rows.Num() - 1) * RowGap;
    }
    const float Top = Scale.Edge + TopUnits * Scale.Unit;
    const float Right = static_cast<float>(InContext.Viewport.X) - Scale.Edge;
    Box = FSlateRect(Right - Width, Top, Right, Top + CyberlaneHudDialog::HeadHeight(InContext) + ListHeight + 2.f);
  }

private:
  virtual void Draw(const FSurface& Surface) const override {
    const FCyberlaneUiStyle& Style = Surface.Style();
    const float Size = Surface.Scale().Text;
    const FSlateRect Dialog(0.f, 0.f, Box.Right - Box.Left, Box.Bottom - Box.Top);
    Frame(Surface, Dialog);
    const FSlateRect Inside = Dialog.InsetBy(1.f);
    // "Controls" stands in the browser's drawing code (toolsPanel.ts), shown as a HUD label.
    static const FString Title(TEXT("CONTROLS"));
    CyberlaneHudDialog::DrawHead(Surface, Inside, Title, true, Pointer);
    Surface.Lift();
    const FInk KeyInk(Style.Mono(Size), Style.CAccent), TextInk(Style.Text(Size), Style.HudInkSoft);
    const float Line = Size * BodyLine;
    float Y = Inside.Top + CyberlaneHudDialog::HeadHeight(Surface.Context) + ListPad;
    for (const FRow& Row : Rows) {
      Text(Surface, FVector2D(Inside.Left + ListPad, Y + Line * 0.5f), *Row.Keys, KeyInk, EAlign::Start, EAlign::Centre);
      for (const FString& Wrapped : Row.Lines) {
        Text(Surface, FVector2D(Inside.Left + ListPad + KeysWidth + ColumnGap, Y + Line * 0.5f), Wrapped, TextInk, EAlign::Start, EAlign::Centre);
        Y += Line;
      }
      if (Row.Lines.IsEmpty()) Y += Line;
      Y += RowGap;
    }
  }

  virtual void OnClick() override {
    const FSlateRect Dialog = FSlateRect(0.f, 0.f, Box.Right - Box.Left, Box.Bottom - Box.Top).InsetBy(1.f);
    if (Pointer.Clicked(CyberlaneHudDialog::CloseBox(*Context, Dialog))) CyberlaneHudDialog::OpenOf(*Context).bHelp = false;
  }

  TArray<FRow> Rows;
  float KeysWidth = 0.f, ListHeight = 0.f, LaidWidth = 0.f, LaidText = 0.f;
};

}  // namespace HelpPanel

CYBERLANE_REGISTER(Screen, HelpPanel) {
  Registry.Add(TEXT("HelpPanel"), CyberlaneHud::Entry<HelpPanel::SElement>(16, &CyberlaneHud::InMatch));
}
