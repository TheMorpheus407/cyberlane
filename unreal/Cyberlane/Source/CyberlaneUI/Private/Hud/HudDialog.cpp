// The dialogs' shared pieces: see HudDialog.h. Design: docs/unreal/modules/ui/hud.md (conventions, ToolsPanel.cpp),
// docs/unreal/modules/ui/tokens.md (SButton's states, SKeyCap, SScroll).
#include "HudDialog.h"

#include "Common/UiBrushes.h"

namespace CyberlaneHudDialog {
namespace HudDialog {

using namespace CyberlaneHudPaint;

// hud.css:183-189, hud-dialogs.css:3-12, in HUD units unless said.
constexpr float ToolIcon = 14.f;
constexpr float ToolGap = 6.f;
constexpr float HeadPadY = 9.f;
constexpr float HeadPadX = 13.f;
constexpr float TitleSize = 17.f;
constexpr float TitleTracking = -0.025f;
constexpr float CloseSide = 26.f;
// tokens.md, SKeyCap (px).
constexpr float CapHeight = 16.f;
constexpr float CapPad = 3.f;
// tokens.md, SScroll (px).
constexpr float ThumbWidth = 6.f;
constexpr float LeastThumb = 16.f;

FSlateFontInfo ToolFont(const FCyberlaneUiContext& Context, const FTool& Tool) {
  return Tool.bMono ? Context.Style->Mono(Context.Scale.Text, 600) : Context.Style->Text(Context.Scale.Text, 600);
}

FSlateFontInfo CapFont(const FCyberlaneUiContext& Context) {
  return Context.Style->Text(Context.Style->TMicro, 800);
}

float ContentWidth(const FCyberlaneUiContext& Context, const FTool& Tool, float PixelScale) {
  const float U = Context.Scale.Unit;
  float Width = 0.f;
  int32 Parts = 0;
  if (Tool.Icon.Index != INDEX_NONE) {
    Width += ToolIcon * U;
    ++Parts;
  }
  if (!Tool.Text.IsEmpty()) {
    Width += Measure(ToolFont(Context, Tool), Tool.Text, PixelScale).X;
    ++Parts;
  }
  if (!Tool.Key.IsEmpty()) {
    Width += KeyCapWidth(Context, Tool.Key, PixelScale);
    ++Parts;
  }
  return Width + FMath::Max(0, Parts - 1) * ToolGap * U;
}

}  // namespace HudDialog

void FPointer::Move(const FGeometry& Geometry, const FPointerEvent& Event) {
  At = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
  bInside = true;
}

void FPointer::Leave() {
  bInside = false;
}

void FPointer::Press(const FGeometry& Geometry, const FPointerEvent& Event) {
  Move(Geometry, Event);
  bDown = true;
  DownAt = At;
}

bool FPointer::Clicked(const FSlateRect& Box) const {
  return bDown && Box.ContainsPoint(FVector2f(DownAt)) && Box.ContainsPoint(FVector2f(At));
}

void FPointer::Release() {
  bDown = false;
}

bool FPointer::Over(const FSlateRect& Box) const {
  return bInside && Box.ContainsPoint(FVector2f(At));
}

bool FPointer::Holds(const FSlateRect& Box) const {
  return bDown && Box.ContainsPoint(FVector2f(DownAt)) && Over(Box);
}

FVector2D ToolSize(const FCyberlaneUiContext& Context, const FTool& Tool, float PixelScale) {
  const float U = Context.Scale.Unit;
  const float Least = Tool.LeastUnits * U;
  return FVector2D(FMath::Max(Least, HudDialog::ContentWidth(Context, Tool, PixelScale) + Tool.PadUnits * U * 2.f + 2.f), Least);
}

void DrawTool(const CyberlaneHudPaint::FSurface& Surface, const FSlateRect& InBox, const FTool& Tool, const FPointer& Pointer) {
  using namespace CyberlaneHudPaint;
  using namespace HudDialog;
  const FCyberlaneUiStyle& Style = Surface.Style();
  const float U = Surface.Scale().Unit;
  const bool bHovered = Pointer.Over(InBox);
  const bool bPressed = Pointer.Holds(InBox);
  // A pressed button moves down one pixel (tokens.md, SButton).
  const FSlateRect Box = bPressed ? InBox.OffsetBy(FVector2f(0.f, 1.f)) : InBox;
  FLinearColor Ground = Tool.Fill.Get(Style.HudRaised), Edge = Tool.Line.Get(Style.HudBorderSoft);
  if (!Tool.bKeepTone || bPressed) {
    if (bPressed) {
      Ground = Style.CPanel;
      Edge = Style.CLineStrong;
    } else if (bHovered) {
      Ground = Style.CHover;
      Edge = Style.CLineStrong;
    }
  }
  if (Tool.Glow) {
    const FGeometry Child = Surface.Geometry.MakeChild(FVector2f(Box.Right - Box.Left, Box.Bottom - Box.Top), FSlateLayoutTransform(FVector2f(Box.Left, Box.Top)));
    CyberlaneUiBrushes::Shadow({Surface.Out, Surface.Layer, Child, Surface.Opacity}, *Tool.Glow);
  }
  Fill(Surface, Box, Ground);
  Border(Surface, Box, Edge);
  Surface.Lift();
  const FLinearColor Ink = Tool.Ink.Get(Style.CInk);
  const float Middle = (Box.Top + Box.Bottom) * 0.5f;
  float X = (Box.Left + Box.Right) * 0.5f - ContentWidth(Surface.Context, Tool, Surface.PixelScale()) * 0.5f;
  if (Tool.Icon.Index != INDEX_NONE) {
    const float Side = ToolIcon * U;
    Icon(Surface, FSlateRect(X, Middle - Side * 0.5f, X + Side, Middle + Side * 0.5f), Tool.Icon, Tool.IconInk.Get(Style.CAccent));
    X += Side + ToolGap * U;
  }
  if (!Tool.Text.IsEmpty()) {
    X = Text(Surface, FVector2D(X, Middle), Tool.Text, FInk(ToolFont(Surface.Context, Tool), Ink), EAlign::Start, EAlign::Centre).Right + ToolGap * U;
  }
  if (!Tool.Key.IsEmpty()) DrawKeyCap(Surface, FVector2D(X, Middle), Tool.Key);
  Surface.Layer -= 1;
}

const FTool& CloseTool() {
  static const FTool Tool = [] {
    FTool Close;
    Close.Icon = CyberlaneIcon::Find(ECyberlaneIconFamily::Line, FStringView(TEXT("close")));
    Close.LeastUnits = HudDialog::CloseSide;
    Close.PadUnits = 0.f;
    return Close;
  }();
  return Tool;
}

float HeadHeight(const FCyberlaneUiContext& Context) {
  return (HudDialog::HeadPadY * 2.f + HudDialog::CloseSide) * Context.Scale.Unit + 1.f;
}

FSlateRect CloseBox(const FCyberlaneUiContext& Context, const FSlateRect& Dialog) {
  const float U = Context.Scale.Unit;
  const float Side = HudDialog::CloseSide * U;
  const float Right = Dialog.Right - HudDialog::HeadPadX * U;
  const float Top = Dialog.Top + HudDialog::HeadPadY * U;
  return FSlateRect(Right - Side, Top, Right, Top + Side);
}

FSlateRect DrawHead(const CyberlaneHudPaint::FSurface& Surface, const FSlateRect& Dialog, const FString& Title, bool bLabel, const FPointer& Pointer,
                    const FString& Key) {
  using namespace CyberlaneHudPaint;
  using namespace HudDialog;
  const FCyberlaneUiStyle& Style = Surface.Style();
  const FCyberlaneUiScale& Scale = Surface.Scale();
  const float U = Scale.Unit;
  const float Height = HeadHeight(Surface.Context);
  const FSlateRect Head(Dialog.Left, Dialog.Top, Dialog.Right, Dialog.Top + Height);
  Gradient(Surface, FSlateRect(Head.Left, Head.Top, Head.Right, Head.Bottom - Surface.Hair()), Style.TerminalCell);
  Surface.Lift();
  Fill(Surface, FSlateRect(Head.Left, Head.Bottom - Surface.Hair(), Head.Right, Head.Bottom), Style.AlloyEdge);
  const float Middle = Head.Top + (Height - 1.f) * 0.5f;
  FSlateRect Close(0.f, 0.f, 0.f, 0.f);
  float Right = Head.Right - HeadPadX * U;
  if (Key.IsEmpty()) {
    Close = CloseBox(Surface.Context, Dialog);
    DrawTool(Surface, Close, CloseTool(), Pointer);
    Right = Close.Left;
  } else {
    const float Width = KeyCapWidth(Surface.Context, Key, Surface.PixelScale());
    DrawKeyCap(Surface, FVector2D(Right - Width, Middle), Key);
    Right -= Width;
  }
  const FInk Ink = bLabel ? FInk(Style.HudLabel(Scale.Micro), Style.HudInkSoft) : FInk(Style.Text(TitleSize * U, 800, TitleTracking), Style.CInk);
  TextIn(Surface, FSlateRect(Head.Left + HeadPadX * U, Head.Top, Right - Style.S3, Head.Bottom - 1.f), Title, Ink);
  return Close;
}

float KeyCapWidth(const FCyberlaneUiContext& Context, const FString& Key, float PixelScale) {
  using namespace HudDialog;
  return FMath::Max(CapHeight, static_cast<float>(CyberlaneHudPaint::Measure(CapFont(Context), Key, PixelScale).X) + CapPad * 2.f + 2.f);
}

FSlateRect DrawKeyCap(const CyberlaneHudPaint::FSurface& Surface, FVector2D LeftCentre, const FString& Key) {
  using namespace CyberlaneHudPaint;
  using namespace HudDialog;
  const FCyberlaneUiStyle& Style = Surface.Style();
  const float Width = KeyCapWidth(Surface.Context, Key, Surface.PixelScale());
  const FSlateRect Cap(LeftCentre.X, LeftCentre.Y - CapHeight * 0.5f, LeftCentre.X + Width, LeftCentre.Y + CapHeight * 0.5f);
  Fill(Surface, Cap, Style.CVoid);
  Border(Surface, Cap, Style.CLineStrong);
  Surface.Lift();
  TextIn(Surface, Cap, Key, FInk(CapFont(Surface.Context), Style.CInk), EAlign::Centre, false);
  Surface.Layer -= 1;
  return Cap;
}

void Wrap(const FSlateFontInfo& Font, const FString& Text, float MaxWidth, float PixelScale, TArray<FString>& OutLines) {
  OutLines.Reset();
  TArray<FString> Paragraphs;
  Text.ParseIntoArrayLines(Paragraphs, false);
  auto Fits = [&](const FString& Line) { return CyberlaneHudPaint::Measure(Font, Line, PixelScale).X <= MaxWidth; };
  for (const FString& Paragraph : Paragraphs) {
    TArray<FString> Words;
    Paragraph.ParseIntoArray(Words, TEXT(" "), true);
    FString Line;
    for (FString& Word : Words) {
      const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
      if (Fits(Longer)) {
        Line = Longer;
        continue;
      }
      if (!Line.IsEmpty()) OutLines.Add(MoveTemp(Line));
      Line.Reset();
      // A word wider than the line breaks anywhere.
      while (!Fits(Word) && Word.Len() > 1) {
        int32 Kept = Word.Len() - 1;
        while (Kept > 1 && !Fits(Word.Left(Kept))) --Kept;
        OutLines.Add(Word.Left(Kept));
        Word.RightChopInline(Kept);
      }
      Line = MoveTemp(Word);
    }
    OutLines.Add(MoveTemp(Line));
  }
}

FClip::FClip(const CyberlaneHudPaint::FSurface& InSurface, const FSlateRect& Box) : Surface(InSurface) {
  const FGeometry Child = Surface.Geometry.MakeChild(FVector2f(Box.Right - Box.Left, Box.Bottom - Box.Top), FSlateLayoutTransform(FVector2f(Box.Left, Box.Top)));
  Surface.Out.PushClip(FSlateClippingZone(Child));
}

FClip::~FClip() {
  Surface.Out.PopClip();
}

void DrawScrollThumb(const CyberlaneHudPaint::FSurface& Surface, const FSlateRect& View, float ContentHeight, float Offset) {
  using namespace HudDialog;
  const float Height = View.Bottom - View.Top;
  // Half a unit of slack: a view made exactly as high as its content differs from it by rounding, and showed a thumb
  // over its whole height.
  if (ContentHeight <= Height + 0.5f || Height <= 0.f) return;
  const float Thumb = FMath::Max(LeastThumb, Height * Height / ContentHeight);
  const float Top = View.Top + (Height - Thumb) * FMath::Clamp(Offset / (ContentHeight - Height), 0.f, 1.f);
  CyberlaneHudPaint::Fill(Surface, FSlateRect(View.Right - ThumbWidth, Top, View.Right, Top + Thumb), Surface.Style().CLineStrong);
}

}  // namespace CyberlaneHudDialog

FCyberlaneUiOpen& CyberlaneHudDialog::OpenOf(const FCyberlaneUiContext& Context) {
  return const_cast<FCyberlaneUiContext&>(Context).Open;
}

void SCyberlaneHudDialog::Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext) {
  SCyberlaneHudElement::Construct(InArgs, InContext);
  SetVisibility(EVisibility::Visible);
}

FReply SCyberlaneHudDialog::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) {
  Pointer.Move(Geometry, Event);
  Invalidate(EInvalidateWidgetReason::Paint);
  return FReply::Handled();
}

void SCyberlaneHudDialog::OnMouseLeave(const FPointerEvent& Event) {
  SCyberlaneHudElement::OnMouseLeave(Event);
  Pointer.Leave();
  Invalidate(EInvalidateWidgetReason::Paint);
}

FReply SCyberlaneHudDialog::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) {
  if (Event.GetEffectingButton() == EKeys::LeftMouseButton) {
    Pointer.Press(Geometry, Event);
    Invalidate(EInvalidateWidgetReason::Paint);
    return FReply::Handled().CaptureMouse(AsShared());
  }
  // No button reaches the field through a dialog.
  return FReply::Handled();
}

FReply SCyberlaneHudDialog::OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) {
  return OnMouseButtonDown(Geometry, Event);
}

FReply SCyberlaneHudDialog::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) {
  if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !Pointer.bDown) return FReply::Handled();
  Pointer.Move(Geometry, Event);
  OnClick();
  Pointer.Release();
  Invalidate(EInvalidateWidgetReason::Paint);
  return FReply::Handled().ReleaseMouseCapture();
}

FReply SCyberlaneHudDialog::OnMouseWheel(const FGeometry&, const FPointerEvent& Event) {
  OnWheel(Event.GetWheelDelta());
  Invalidate(EInvalidateWidgetReason::Paint);
  return FReply::Handled();
}
