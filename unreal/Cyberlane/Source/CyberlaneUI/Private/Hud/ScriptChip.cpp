// The chip of the player's running script above the minimap, and its panel. Design: docs/unreal/modules/ui/hud.md,
// section ScriptChip.cpp. Browser reference: game/hud/scriptChip.ts:32-124, ui/hud-scripts.css:1-37.
#include "HudDialog.h"
#include "Minimap.h"

namespace ScriptChip {

using namespace CyberlaneHudPaint;

// hud-scripts.css:1-37; px unless said.
constexpr float ChipUnits = 23.f, ChipPadUnits = 8.f, ChipGapUnits = 6.f;
constexpr float ChipIcon = 12.f;
constexpr float PanelLift = 5.f;
constexpr float PanelPx = 300.f, PanelVw = 27.f, PanelVh = 48.f;
constexpr float BodyGapUnits = 5.f;
constexpr float SwitchGap = 4.f, CheckSide = 14.f, CheckRing = 2.f;
constexpr float PauseUnits = 24.f, PauseBelow = 4.f;
constexpr float MeterHeight = 4.f;
constexpr float LogHeight = 78.f, LogPadX = 5.f, LogPadY = 4.f, LogLine = 1.4f;
constexpr float BodyLine = 1.4f, LabelLine = 1.2f;
constexpr float WheelStep = 48.f;
constexpr int32 SwitchCount = 4;
// The switches' domains as ScriptSwitch names them, and their labels (the browser's model worded them; the view
// carries the four booleans only).
const char* const Domains[SwitchCount] = {"movement", "attack", "programs", "shop"};
const TCHAR* const SwitchLabels[SwitchCount] = {TEXT("Movement"), TEXT("Attack"), TEXT("Programs"), TEXT("Shop")};

class SElement final : public SCyberlaneHudDialog {
public:
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext) {
    SCyberlaneHudDialog::Construct(InArgs, InContext);
    Glyph = CyberlaneIcon::Find(ECyberlaneIconFamily::Line, FStringView(TEXT("script")));
    Pause.LeastUnits = PauseUnits;
  }

  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::ScriptPanel& Model = InContext.Frame->hud.scriptPanel;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const FCyberlaneUiScale& Scale = InContext.Scale;
    const float U = Scale.Unit, Pixels = PaintedScale();
    Name.Set(Model.name);
    State.Set(Model.state);
    Mood = Model.mood;
    bOpen = InContext.Open.bScriptPanel;

    // The chip: above the map frame, right-aligned, at most as wide as the dock.
    const FSlateRect Map = CyberlaneMinimap::FrameBox(InContext);
    const float DockRight = static_cast<float>(InContext.Viewport.X) - Scale.Edge;
    const float DockWidth = Map.Right > Map.Left ? Map.Right - Map.Left : 0.f;
    const float ChipBottom = (Map.Bottom > Map.Top ? Map.Top : static_cast<float>(InContext.Viewport.Y) - Scale.Edge) - CyberlaneMinimap::DockGap * U;
    const float StateWidth = Measure(Style.Mono(Scale.Micro, 600), *State, Pixels).X;
    const float Fixed = ChipPadUnits * U * 2.f + 2.f + ChipIcon + ChipGapUnits * U * 2.f + StateWidth;
    const float NameWidth = Measure(Style.Text(Scale.Text, 600), *Name, Pixels).X;
    const float ChipWidth = DockWidth > 0.f ? FMath::Min(DockWidth, Fixed + NameWidth) : Fixed + NameWidth;
    const FSlateRect ChipOnScreen(DockRight - ChipWidth, ChipBottom - ChipUnits * U, DockRight, ChipBottom);
    if (!bOpen) {
      Box = ChipOnScreen;
      Chip = FSlateRect(0.f, 0.f, ChipWidth, ChipUnits * U);
      return;
    }

    // The panel above the chip.
    const float Width = FMath::Min(PanelPx, Scale.Vw(PanelVw));
    const float TextWidth = Width - 2.f - Scale.Pad * 2.f;
    bool bLaid = Width != LaidWidth;
    LaidWidth = Width;
    auto Lines = [&](FCyberlaneHudText& Kept, cl::view::Text From, const FSlateFontInfo& Font, TArray<FString>& Out) {
      if (Kept.Set(From) || bLaid) CyberlaneHudDialog::Wrap(Font, *Kept, TextWidth, Pixels, Out);
    };
    const FSlateFontInfo Small = Style.Text(Scale.Micro), Body = Style.Text(Scale.Text);
    Lines(Info, Model.info, Small, InfoLines);
    Lines(Error, Model.error, Body, ErrorLines);
    Lines(Instructions, Model.instructions, Small, InstructionLines);
    Lines(Timing, Model.timing, Small, TimingLines);
    Lines(Priority, Model.priority, Small, PriorityLines);
    if (PauseLabel.Set(Model.pauseLabel)) Pause.Text = *PauseLabel;
    bHalted = Mood == cl::view::ScriptPanel::Mood::Halted;
    bCanSwitch = Model.canSwitch && !bHalted;
    Checked[0] = Model.movement;
    Checked[1] = Model.attack;
    Checked[2] = Model.programs;
    Checked[3] = Model.shop;
    LastWindow = FMath::Clamp(Model.lastWindow, 0.f, 1.f);
    // The log's last lines that its box holds.
    const float LogLineHeight = Scale.Micro * LogLine;
    const int32 Held = FMath::Max(1, FMath::FloorToInt32((LogHeight - LogPadY * 2.f) / LogLineHeight));
    const int32 First = FMath::Max(0, static_cast<int32>(Model.log.size()) - Held);
    Log.SetNum(static_cast<int32>(Model.log.size()) - First, EAllowShrinking::No);
    for (int32 Index = 0; Index < Log.Num(); ++Index) Log[Index].Set(Model.log[First + Index]);

    // The body's rows from the top, in the panel's own coordinates (before scrolling).
    const float Gap = BodyGapUnits * U, Small_ = Scale.Micro * BodyLine, Line = Scale.Text * BodyLine, Label = Scale.Micro * LabelLine;
    float Y = Scale.Pad;
    auto Row = [&](float Height) {
      const float At = Y;
      if (Height > 0.f) Y += Height + Gap;
      return At;
    };
    InfoAt = Row(InfoLines.Num() * Small_);
    ErrorAt = Row(ErrorLines.Num() * Line);
    SwitchesAt = Row(Line * 2.f + SwitchGap);
    PauseAt = Row(bHalted || PauseLabel.IsEmpty() ? 0.f : PauseUnits * U + PauseBelow);
    WindowLabelAt = Row(Label);
    MeterAt = Row(MeterHeight);
    InstructionsAt = Row(InstructionLines.Num() * Small_);
    TimingAt = Row(TimingLines.Num() * Small_);
    PriorityAt = Row(PriorityLines.Num() * Small_);
    LogLabelAt = Row(Label);
    LogAt = Row(FMath::Min(LogHeight, FMath::Max(1, Log.Num()) * LogLineHeight + LogPadY * 2.f));
    BodyHeight = Y - Gap + Scale.Pad;
    const float Head = CyberlaneHudDialog::HeadHeight(InContext);
    ViewHeight = FMath::Max(0.f, FMath::Min(BodyHeight, Scale.Vh(PanelVh) - Head - 2.f));
    Scroll = FMath::Clamp(Scroll, 0.f, FMath::Max(0.f, BodyHeight - ViewHeight));
    const float PanelHeight = Head + ViewHeight + 2.f;
    const float Left = FMath::Min(ChipOnScreen.Left, DockRight - Width);
    Box = FSlateRect(Left, ChipOnScreen.Top - PanelLift - PanelHeight, DockRight, ChipOnScreen.Bottom);
    const float Wide = Box.Right - Box.Left;
    Panel = FSlateRect(Wide - Width, 0.f, Wide, PanelHeight);
    Chip = FSlateRect(Wide - ChipWidth, PanelHeight + PanelLift, Wide, PanelHeight + PanelLift + ChipUnits * U);
  }

private:
  FLinearColor StateColour(const FCyberlaneUiStyle& Style) const {
    return Mood == cl::view::ScriptPanel::Mood::Running ? Style.COk : Mood == cl::view::ScriptPanel::Mood::Paused ? Style.CWarn : Style.CBad;
  }

  FSlateRect View() const {
    const FSlateRect In = Panel.InsetBy(1.f);
    return FSlateRect(In.Left, In.Top + CyberlaneHudDialog::HeadHeight(*Context), In.Right, In.Bottom);
  }

  /** A switch's row (box and label) in the element's coordinates. */
  FSlateRect SwitchBox(int32 Index) const {
    const FSlateRect Body = View();
    const float Pad = Context->Scale.Pad, Line = Context->Scale.Text * BodyLine;
    const float Column = (Body.Right - Body.Left - Pad * 2.f - SwitchGap) * 0.5f;
    const float Left = Body.Left + Pad + (Index % 2) * (Column + SwitchGap);
    const float Top = Body.Top - Scroll + SwitchesAt + (Index / 2) * (Line + SwitchGap);
    return FSlateRect(Left, Top, Left + Column, Top + Line);
  }

  FSlateRect PauseBox() const {
    const FSlateRect Body = View();
    const FVector2D Size = CyberlaneHudDialog::ToolSize(*Context, Pause, PaintedScale());
    const float Left = Body.Left + Context->Scale.Pad, Top = Body.Top - Scroll + PauseAt;
    return FSlateRect(Left, Top, Left + Size.X, Top + Size.Y);
  }

  virtual void Draw(const FSurface& Surface) const override {
    const FCyberlaneUiStyle& Style = Surface.Style();
    const FCyberlaneUiScale& Scale = Surface.Scale();
    const float U = Scale.Unit;
    const FLinearColor Tone = StateColour(Style);
    const int32 Base = Surface.Layer;
    // The chip: a tool button in a HUD frame; name, then the state's word in the state's colour.
    {
      const bool bHover = Pointer.Over(Chip), bHeld = Pointer.Holds(Chip);
      const FSlateRect Shown = bHeld ? Chip.OffsetBy(FVector2f(0.f, 1.f)) : Chip;
      Frame(Surface, Shown);
      Fill(Surface, Shown.InsetBy(1.f), bHeld ? Style.CPanel : bHover ? Style.CHover : Style.HudSurface);
      Border(Surface, Shown, bHover ? Style.CLineStrong : Style.HudBorder);
      Surface.Lift();
      const float Middle = (Shown.Top + Shown.Bottom) * 0.5f;
      const float Left = Shown.Left + 1.f + ChipPadUnits * U;
      Icon(Surface, FSlateRect(Left, Middle - ChipIcon * 0.5f, Left + ChipIcon, Middle + ChipIcon * 0.5f), Glyph, Tone);
      const float StateLeft = Text(Surface, FVector2D(Shown.Right - 1.f - ChipPadUnits * U, Middle), *State, FInk(Style.Mono(Scale.Micro, 600), Tone), EAlign::End,
                                   EAlign::Centre).Left;
      TextIn(Surface, FSlateRect(Left + ChipIcon + ChipGapUnits * U, Shown.Top, StateLeft - ChipGapUnits * U, Shown.Bottom), *Name, FInk(Style.Text(Scale.Text, 600), Style.CInk));
    }
    if (!bOpen) return;

    Surface.Layer = Base;
    Frame(Surface, Panel);
    Fill(Surface, FSlateRect(Panel.Left, Panel.Top, Panel.Right, Panel.Top + Surface.Hair()), Tone);
    CyberlaneHudDialog::DrawHead(Surface, Panel.InsetBy(1.f), *Name, false, Pointer);
    Surface.Lift();
    const FSlateRect Body = View();
    {
      const CyberlaneHudDialog::FClip Clip(Surface, Body);
      DrawBody(Surface, Body, Tone);
    }
    Surface.Layer += 3;
    CyberlaneHudDialog::DrawScrollThumb(Surface, Body, BodyHeight, Scroll);
  }

  void DrawBody(const FSurface& Surface, const FSlateRect& Body, const FLinearColor& Tone) const {
    const FCyberlaneUiStyle& Style = Surface.Style();
    const FCyberlaneUiScale& Scale = Surface.Scale();
    const float Left = Body.Left + Scale.Pad, Right = Body.Right - Scale.Pad, Top = Body.Top - Scroll;
    const float Small = Scale.Micro * BodyLine, Line = Scale.Text * BodyLine;
    const int32 Base = Surface.Layer;
    auto Paragraph = [&](const TArray<FString>& Lines, float At, const FInk& Ink, float Height) {
      float Y = Top + At;
      for (const FString& Wrapped : Lines) {
        Text(Surface, FVector2D(Left, Y + Height * 0.5f), Wrapped, Ink, EAlign::Start, EAlign::Centre);
        Y += Height;
      }
    };
    const FInk Soft(Style.Text(Scale.Micro), Style.HudInkSoft);
    const FInk Label(Style.HudLabel(Scale.Micro), Style.HudInkSoft);
    Paragraph(InfoLines, InfoAt, Soft, Small);
    Paragraph(ErrorLines, ErrorAt, FInk(Style.Text(Scale.Text), Style.CBad), Line);
    for (int32 Index = 0; Index < SwitchCount; ++Index) {
      const FSlateRect Row = SwitchBox(Index);
      const float Middle = (Row.Top + Row.Bottom) * 0.5f;
      const FSlateRect Check(Row.Left, Middle - CheckSide * 0.5f, Row.Left + CheckSide, Middle + CheckSide * 0.5f);
      // tokens.md, SCheck: the box, and when on the accent border, a ring of the ground and the accent centre.
      Surface.Layer = Base;
      Fill(Surface, Check, Style.CBg);
      Border(Surface, Check, !bCanSwitch ? Style.CLine : Checked[Index] ? Style.CAccent : Style.CLineStrong);
      Surface.Lift();
      if (Checked[Index]) Fill(Surface, Check.InsetBy(1.f + CheckRing), Style.CAccent);
      Text(Surface, FVector2D(Check.Right + SwitchGap, Middle), SwitchLabels[Index], FInk(Style.Text(Scale.Text), bCanSwitch ? Style.CInk : Style.CInk3), EAlign::Start,
           EAlign::Centre);
    }
    Surface.Layer = Base;
    if (!bHalted && !PauseLabel.IsEmpty()) CyberlaneHudDialog::DrawTool(Surface, PauseBox(), Pause, Pointer);
    // "Last window" and "Log" are the widget's own (hud.md marks them).
    static const FString WindowLabel(TEXT("LAST WINDOW")), LogLabel(TEXT("LOG")), NoOutput(TEXT("No output"));
    const float LabelHeight = Scale.Micro * LabelLine;
    Text(Surface, FVector2D(Left, Top + WindowLabelAt + LabelHeight * 0.5f), WindowLabel, Label, EAlign::Start, EAlign::Centre);
    const FSlateRect Meter(Left, Top + MeterAt, Right, Top + MeterAt + MeterHeight);
    Fill(Surface, Meter, Style.HudInset);
    Surface.Lift();
    Fill(Surface, FSlateRect(Meter.Left, Meter.Top, Meter.Left + (Meter.Right - Meter.Left) * LastWindow, Meter.Bottom), Style.CAccent);
    Paragraph(InstructionLines, InstructionsAt, Soft, Small);
    Paragraph(TimingLines, TimingAt, Soft, Small);
    Paragraph(PriorityLines, PriorityAt, FInk(Style.Text(Scale.Micro), Style.CAccent), Small);
    Text(Surface, FVector2D(Left, Top + LogLabelAt + LabelHeight * 0.5f), LogLabel, Label, EAlign::Start, EAlign::Centre);
    const float LogLineHeight = Scale.Micro * LogLine;
    const FSlateRect LogBox(Left, Top + LogAt, Right, Top + LogAt + FMath::Min(LogHeight, FMath::Max(1, Log.Num()) * LogLineHeight + LogPadY * 2.f));
    Surface.Layer = Base;
    Fill(Surface, LogBox, Style.HudInset);
    Surface.Lift();
    if (Log.IsEmpty()) {
      Text(Surface, FVector2D(LogBox.Left + LogPadX, LogBox.Top + LogPadY + LogLineHeight * 0.5f), NoOutput, Soft, EAlign::Start, EAlign::Centre);
    }
    const FInk LogInk(Style.Mono(Scale.Micro), Style.HudInkSoft);
    for (int32 Index = 0; Index < Log.Num(); ++Index) {
      TextIn(Surface, FSlateRect(LogBox.Left + LogPadX, LogBox.Top + LogPadY + Index * LogLineHeight, LogBox.Right - LogPadX, LogBox.Top + LogPadY + (Index + 1) * LogLineHeight),
             *Log[Index], LogInk);
    }
    Surface.Layer = Base;
  }

  virtual void OnClick() override {
    FCyberlaneUiOpen& Open = CyberlaneHudDialog::OpenOf(*Context);
    if (Pointer.Clicked(Chip)) {
      Open.bScriptPanel = !Open.bScriptPanel;
      return;
    }
    if (!bOpen) return;
    if (Pointer.Clicked(CyberlaneHudDialog::CloseBox(*Context, Panel.InsetBy(1.f)))) {
      Open.bScriptPanel = false;
      return;
    }
    if (!View().ContainsPoint(FVector2f(Pointer.At))) return;
    if (!bHalted && !PauseLabel.IsEmpty() && Pointer.Clicked(PauseBox())) {
      Context->Send(cl::view::ScriptsPause{});
      return;
    }
    for (int32 Index = 0; bCanSwitch && Index < SwitchCount; ++Index) {
      if (Pointer.Clicked(SwitchBox(Index))) Context->Send(cl::view::ScriptSwitch{Domains[Index], !Checked[Index]});
    }
  }

  virtual void OnWheel(float Notches) override { Scroll -= Notches * WheelStep; }

  FCyberlaneHudText Name, State, Info, Error, Instructions, Timing, Priority, PauseLabel;
  TArray<FString> InfoLines, ErrorLines, InstructionLines, TimingLines, PriorityLines;
  TArray<FCyberlaneHudText> Log;
  CyberlaneHudDialog::FTool Pause;
  CyberlaneIcon::FGlyph Glyph;
  cl::view::ScriptPanel::Mood Mood = cl::view::ScriptPanel::Mood::Running;
  /** The chip and the panel inside the element's box. */
  FSlateRect Chip = FSlateRect(0.f, 0.f, 0.f, 0.f), Panel = FSlateRect(0.f, 0.f, 0.f, 0.f);
  float InfoAt = 0.f, ErrorAt = 0.f, SwitchesAt = 0.f, PauseAt = 0.f, WindowLabelAt = 0.f, MeterAt = 0.f, InstructionsAt = 0.f, TimingAt = 0.f, PriorityAt = 0.f,
        LogLabelAt = 0.f, LogAt = 0.f;
  float LaidWidth = 0.f, BodyHeight = 0.f, ViewHeight = 0.f, Scroll = 0.f, LastWindow = 0.f;
  bool Checked[SwitchCount] = {};
  bool bOpen = false, bHalted = false, bCanSwitch = false;
};

/** Shown while the player runs a script (the view words its chip then). */
bool Shown(const cl::view::Frame& Frame) {
  return Frame.screen == cl::view::Screen::Match && !Frame.hud.script.chip.empty();
}

}  // namespace ScriptChip

CYBERLANE_REGISTER(Screen, ScriptChip) {
  Registry.Add(TEXT("ScriptChip"), CyberlaneHud::Entry<ScriptChip::SElement>(14, &ScriptChip::Shown));
}
