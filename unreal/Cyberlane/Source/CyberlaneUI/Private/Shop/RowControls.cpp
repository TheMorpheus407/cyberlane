// The parts the row files share (RowControls.h): the hold, pips, the price column, the − and +, and the row's base
// with its cursor keys, flash, badge and error box.
// Design: docs/unreal/modules/ui/shop.md, sections "What all rows share", "The keyboard cursor", RowControls.cpp.
// Browser reference: packages/client/src/shop/sheetControls.ts, sheetHold.ts, sheetNav.ts, ui/shop-controls.css.
#include "RowControls.h"

#include "Common/STooltip.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace RowControls {
namespace {
// Hold to repeat.
constexpr double FirstRepeatSeconds = 0.38;
constexpr double RepeatSeconds = 0.14;
// The row's notices, on the display clock.
constexpr double FlashSeconds = 1.4;
constexpr double BadgeSeconds = 1.7;
constexpr double BadgeHeldShare = 0.72;
constexpr float BadgeRise = 4.f;
constexpr double HoverSeconds = 0.1;
constexpr float RowRadius = 3.f;
constexpr float EdgeLine = 2.f;

const cl::view::ShopRow* FindRow(const cl::view::Shop& Shop, const std::string& Key) {
  for (const cl::view::List<cl::view::ShopRow>& Rows : {Shop.body, Shop.programs, Shop.passives}) {
    for (const cl::view::ShopRow& Row : Rows) {
      if (Row.key == Key) return &Row;
    }
  }
  return nullptr;
}

double AppSeconds() {
  return FSlateApplication::Get().GetCurrentTime();
}

const TCHAR* GlyphOf(EShopStepGlyph Glyph) {
  switch (Glyph) {
    case EShopStepGlyph::Minus: return TEXT("−");
    case EShopStepGlyph::Plus: return TEXT("+");
    case EShopStepGlyph::Check: return TEXT("✓");
    case EShopStepGlyph::Back: return TEXT("↩");
    case EShopStepGlyph::Remove: return TEXT("×");
  }
  return TEXT("");
}
}  // namespace
}  // namespace RowControls

// ---- FShopHold

void FShopHold::Begin(const std::string& InRow, bool bInUp) {
  Row = InRow;
  bUp = bInUp;
  bHeld = true;
  Elapsed = 0.;
  NextAt = RowControls::FirstRepeatSeconds;
  bOwed = false;
  bWasPending = false;
}

void FShopHold::Step(const cl::view::Frame& Frame, const FCyberlaneUiContext& Ui) {
  if (!bHeld) return;
  const cl::view::Shop& Shop = Frame.shop;
  const cl::view::ShopRow* Model = Shop.open && Shop.view == cl::view::ShopView::Sheet ? RowControls::FindRow(Shop, Row) : nullptr;
  if (!Model) return End();
  const cl::view::Step& Side = bUp ? Model->up : Model->down;
  const bool bPending = Shop.checkout.phase != cl::view::CheckoutPhase::Idle;
  // The step is gone, turned into a sale, or carries a lock that no pending purchase explains.
  if (!Side.exists || Model->down.sells || (!bPending && !Side.lock.empty())) return End();
  // The purchase this hold made failed.
  if (!bPending && bWasPending && Shop.checkout.bad) return End();
  Elapsed += Frame.delta;
  if (bPending) {
    // The timer keeps running and sends nothing; what came due is owed once.
    bWasPending = true;
    if (Elapsed >= NextAt) {
      bOwed = true;
      while (NextAt <= Elapsed) NextAt += RowControls::RepeatSeconds;
    }
    return;
  }
  const bool bSettled = bWasPending;
  bWasPending = false;
  const bool bRepeating = Elapsed >= RowControls::FirstRepeatSeconds;
  if ((bSettled && bRepeating) || bOwed || Elapsed >= NextAt) {
    bOwed = false;
    NextAt = Elapsed + RowControls::RepeatSeconds;
    Ui.Send(cl::view::ShopStep{Row, bUp, true});
  }
}

// ---- FShopEnv

void FShopEnv::Inspect(const std::string& Row, int32 Panel) {
  if (Inspected == Row) return;
  Inspected = Row;
  InspectedPanel = Panel;
  Send(cl::view::ShopInspect{Row});
}

void FShopEnv::InspectNone(const std::string& Row) {
  if (Inspected != Row) return;
  Inspected.clear();
  InspectLeftAt = RowControls::AppSeconds();
  Send(cl::view::ShopInspect{});
}

void FShopEnv::MoveCursor(const cl::view::Intent& Intent, bool bByPointer) {
  bCursorWanted = true;
  bCursorByPointer = bByPointer;
  Send(Intent);
}

void FShopEnv::SendClose() const {
  if (bOrderEditor) {
    Send(cl::view::OrderClose{});
  } else {
    Send(cl::view::ShopToggle{false});
  }
}

// ---- SShopPips

void SShopPips::Construct(const FArguments& InArgs) {
  Dot = InArgs._Env->Vh(5.f, 0.54f, 6.f);
  SetCanTick(false);
}

void SShopPips::Set(const cl::view::Pips& InPips) {
  if (Pips.total == InPips.total && Pips.filled == InPips.filled && Pips.tier == InPips.tier) return;
  const bool bResized = Pips.total != InPips.total;
  Pips = InPips;
  Invalidate(bResized ? EInvalidateWidgetReason::Layout : EInvalidateWidgetReason::Paint);
}

FVector2D SShopPips::ComputeDesiredSize(float) const {
  constexpr float Gap = 3.f;
  return Pips.total > 0 ? FVector2D(Pips.total * Dot + (Pips.total - 1) * Gap, Dot) : FVector2D::ZeroVector;
}

int32 SShopPips::OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId,
                         const FWidgetStyle& InWidgetStyle, bool) const {
  constexpr float Gap = 3.f;
  const FShopPalette& P = FShopPalette::Get();
  const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
  const ShopPaint::FPaint Glows{OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A};
  const ShopPaint::FPaint Dots{OutDrawElements, LayerId + 1, AllottedGeometry, Glows.Opacity};
  const float Top = (AllottedGeometry.GetLocalSize().Y - Dot) * 0.5f;
  for (int32 Index = 0; Index < Pips.total; ++Index) {
    const FSlateRect Rect(Index * (Dot + Gap), Top, Index * (Dot + Gap) + Dot, Top + Dot);
    // Tier 0: the filled dots are blue, the rest empty rings. Above: the filled dots are gold, all others blue.
    const bool bGold = Pips.tier > 0 && Index < Pips.filled;
    const bool bBlue = Pips.tier > 0 ? Index >= Pips.filled : Index < Pips.filled;
    if (bGold || bBlue) {
      const FLinearColor& Colour = bGold ? Style.CGold : Style.TerminalBlue;
      ShopPaint::Glow(Glows, Rect, bGold ? P.PipGoldGlow : P.PipBlueGlow, Dot * 0.5f);
      ShopPaint::Box(Dots, Rect, Colour, Colour, 1.f, Dot * 0.5f);
    } else {
      ShopPaint::Box(Dots, Rect, FLinearColor::Transparent, P.PipRing, 1.f, Dot * 0.5f);
    }
  }
  return LayerId + 1;
}

// ---- SShopPrice

void SShopPrice::Construct(const FArguments& InArgs) {
  Env = InArgs._Env;
  const FCyberlaneUiStyle& Style = Env->Style();
  ChildSlot[SNew(SBox).MinDesiredWidth(Env->Vw(42.f, 3.3f, 58.f)).HAlign(HAlign_Right).VAlign(VAlign_Center)[
      SNew(SHorizontalBox) +
      SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[SAssignNew(Coin, SShopCoin).Size(Env->Vw(13.f, 0.95f, 17.f))] +
      SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Amount, SShopLabel).Font(Style.Text(Env->Vw(11.f, 0.78f, 13.5f), 700))]]];
}

void SShopPrice::Set(const cl::view::ShopRow& Row) {
  using ELook = cl::view::ShopRow::PriceLook;
  const FCyberlaneUiStyle& Style = Env->Style();
  Amount->Show(Row.price);
  // Look and dimming together decide font, colour and coin; applied when one of them changes.
  const int32 Look = static_cast<int32>(Row.priceLook) * 4 + (Row.priceDimmed ? 2 : 0) + (Row.price.empty() ? 1 : 0);
  if (Look == ShownLook) return;
  ShownLook = Look;
  const bool bCoin = Row.priceLook == ELook::Coin && !Row.price.empty();
  Coin->SetVisibility(bCoin ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
  Coin->SetIsDimmed(Row.priceDimmed);
  switch (Row.priceLook) {
    case ELook::Coin:
      Amount->SetFont(Style.Text(Env->Vw(11.f, 0.78f, 13.5f), 700));
      Amount->SetColorAndOpacity(Row.priceDimmed ? Style.CInk3 : Style.CGold);
      Amount->SetTransformPolicy(ETextTransformPolicy::None);
      break;
    case ELook::Plain:
      // `Max`: no coin, small and upper case.
      Amount->SetFont(Style.Text(10.f, 700));
      Amount->SetColorAndOpacity(Style.CInk3);
      Amount->SetTransformPolicy(ETextTransformPolicy::ToUpper);
      break;
    case ELook::Refund:
      Amount->SetFont(Style.Text(Env->Vw(11.f, 0.78f, 13.5f), 700));
      Amount->SetColorAndOpacity(Style.COk);
      Amount->SetTransformPolicy(ETextTransformPolicy::None);
      break;
  }
}

// ---- SShopStepButton

void SShopStepButton::Construct(const FArguments& InArgs) {
  Env = InArgs._Env;
  Glyph = InArgs._Glyph;
  bSub = InArgs._IsSub;
  // After what ToneOf reads: the base asks for the first tone while it is constructed.
  ConstructControl(Env->Ui, true);
  Width = InArgs._Width;
  OnStep = InArgs._OnStep;
  const FCyberlaneUiStyle& Style = Env->Style();
  constexpr float RemoveGlyphPx = 12.5f;
  const bool bPlus = Glyph == EShopStepGlyph::Plus || Glyph == EShopStepGlyph::Check;
  // The + glyph is smaller under the low breakpoint (ui/shop.md, "How sizes are given").
  const float GlyphPx = Glyph == EShopStepGlyph::Remove ? RemoveGlyphPx
                        : bPlus                         ? (Env->IsLow() && !bSub ? 11.5f : Env->Vw(12.5f, 0.94f, 16.f))
                                                        : Env->Vw(13.f, 0.96f, 17.f);
  GlyphFont = Style.Text(GlyphPx, 800);
  GlyphText = RowControls::GlyphOf(Glyph);
  GlyphSize = ShopPaint::Measure(GlyphText, GlyphFont);
  FigureFont = Style.Mono(Env->IsLow() && !bSub ? 7.5f : Env->Vw(7.5f, 0.52f, 9.f), 700);
}

void SShopStepButton::Set(const cl::view::Step& Step, const std::string& InRowKey, bool bInRepeats, bool bOpensWhileLocked) {
  if (RowKey != InRowKey) {
    RowKey = InRowKey;
    SetTag(FName(*(FString(UTF8_TO_TCHAR(RowKey.c_str())) + (IsUp() ? TEXT(" +") : TEXT(" -")))));  // for a script's `shop click`
  }
  bRepeats = bInRepeats;
  const bool bLocked = !Step.lock.empty();
  const bool bWasLit = bLit;
  bLit = Step.exists && !bLocked;
  SetEnabled(bLit || (bOpensWhileLocked && Step.exists));
  if (bLit != bWasLit) Restyle();
  const int32 NewSeconds = Step.lockedSeconds > 0.f ? FMath::CeilToInt32(Step.lockedSeconds) : 0;
  // An option that pays back shows no figure; a sell lock shows its countdown in place of the glyph.
  const int32 NewMissing = Step.exists && bLocked && NewSeconds == 0 && Step.missing > 0.f && Glyph != EShopStepGlyph::Back ? FMath::CeilToInt32(Step.missing) : 0;
  if (NewSeconds != LockedSeconds || NewMissing != Missing) {
    LockedSeconds = NewSeconds;
    Missing = NewMissing;
    const FCyberlaneUiStyle& Style = Env->Style();
    constexpr float CountdownPx = 10.f;
    Figure = LockedSeconds > 0 ? FString::Printf(TEXT("%ds"), LockedSeconds) : Missing > 0 ? FString::Printf(TEXT("−%d"), Missing) : FString();
    FigureSize = Figure.IsEmpty() ? FVector2D::ZeroVector : ShopPaint::Measure(Figure, LockedSeconds > 0 ? Style.Text(CountdownPx) : FigureFont);
  }
  if (KeptTip.Set(Step.tip)) CyberlaneTooltip::SetText(*this, KeptTip.Get());
  const bool bPopChanged = KeptPop.Set(Step.pop);
  const bool bLockChanged = KeptLock.Set(Step.lock);
  if ((bPopChanged || bLockChanged) && Env->Float.Anchor.HasSameObject(this)) Float(bPointerOver || HasKeyboardFocus());
}

void SShopStepButton::SetGlyph(EShopStepGlyph InGlyph) {
  if (Glyph == InGlyph) return;
  Glyph = InGlyph;
  GlyphText = RowControls::GlyphOf(Glyph);
  GlyphSize = ShopPaint::Measure(GlyphText, GlyphFont);
  Restyle();
}

void SShopStepButton::SetChoice(const cl::view::RowChoice& Choice) {
  // The remove button is a choice of its row: a step that exists, locked while the choice is not enabled; under a
  // sell lock the choice's label is the countdown ("6s") and its tooltip the lock.
  cl::view::Step Step;
  Step.exists = true;
  Step.tip = Choice.tip;
  Step.pop = Choice.pop;
  int32 Seconds = 0;
  if (!Choice.enabled) {
    Step.lock = Choice.tip;
    for (const char C : Choice.label) {
      if (C < '0' || C > '9') break;
      Seconds = Seconds * 10 + (C - '0');
    }
  }
  Step.lockedSeconds = static_cast<float>(Seconds);
  Set(Step, RowKey, false);
}

FCyberlaneControlTone SShopStepButton::ToneOf(const FCyberlaneControlState& State) const {
  const FShopPalette& P = FShopPalette::Get();
  const FCyberlaneUiStyle& Style = Env->Style();
  const bool bMinus = IsMinusLook();
  // The empty slot's + is enabled under a lock and keeps the disabled look: only a step that can be taken is lit.
  if (!State.bEnabled || !bLit) {
    return bMinus ? FCyberlaneControlTone{P.MinusOffFill, P.MinusOffBorder, P.MinusOffGlyph} : FCyberlaneControlTone{P.PlusOffFill, P.PlusOffBorder, Style.CInk3};
  }
  if (bMinus) {
    return State.bHovered ? FCyberlaneControlTone{P.MinusHoverFill, Style.TerminalBlue, Style.CInk}
                          : FCyberlaneControlTone{P.MinusFill.Stops[0].Colour, P.MinusBorder, Style.CAccent};
  }
  return State.bHovered ? FCyberlaneControlTone{P.GoldFill.Stops[0].Colour, P.PlusHoverBorder, P.PlusHoverGlyph}
                        : FCyberlaneControlTone{P.GoldFill.Stops[0].Colour, Style.CGold, Style.CGold};
}

void SShopStepButton::OnActivated() {
  if (bActedOnPress) return;  // a repeating button acted when it went down
  OnStep.ExecuteIfBound();
}

int32 SShopStepButton::PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const {
  constexpr float Radius = 3.f;
  const FShopPalette& P = FShopPalette::Get();
  const FCyberlaneUiStyle& Style = Env->Style();
  const FSlateRect Rect = ShopPaint::Whole(Paint.Geometry);
  const FVector2D Size = Rect.GetSize();
  const bool bOn = State.bEnabled && bLit;
  const bool bMinus = IsMinusLook();
  ShopPaint::FPaint Layer = Paint;
  if (bOn && bMinus && State.bHovered) ShopPaint::Glow(Layer, Rect, P.MinusGlow, Radius);
  if (bOn && !bMinus) ShopPaint::Glow(Layer, Rect, State.bHovered ? P.PlusHoverGlow : P.PlusGlow, Radius);
  ++Layer.Layer;
  if (bOn && !bMinus) {
    ShopPaint::Gradient(Layer, Rect, P.GoldFill, Radius);
  } else if (bOn && !State.bHovered) {
    ShopPaint::Gradient(Layer, Rect, P.MinusFill, Radius);
  } else {
    ShopPaint::Box(Layer, Rect, Tone.Fill, FLinearColor::Transparent, 0.f, Radius);
  }
  ++Layer.Layer;
  if (bOn && !bMinus) ShopPaint::HLine(Layer, Radius, 1.f, Size.X - 2.f * Radius, P.PlusTopLine);
  ShopPaint::Box(Layer, Rect, FLinearColor::Transparent, Tone.Line, 1.f, Radius);
  ++Layer.Layer;
  if (LockedSeconds > 0) {
    constexpr float CountdownPx = 10.f;
    ShopPaint::Text(Layer, (Size - FigureSize) * 0.5, Figure, Style.Text(CountdownPx), Style.CInk2);
  } else if (Missing > 0) {
    // The glyph with the missing Credits under it, 1 px lower, as one centred block.
    const double Block = GlyphSize.Y * 0.62 + FigureSize.Y;
    const double Top = (Size.Y - Block) * 0.5;
    ShopPaint::Text(Layer, FVector2D((Size.X - GlyphSize.X) * 0.5, Top - GlyphSize.Y * 0.19), GlyphText, GlyphFont, Tone.Ink);
    ShopPaint::Text(Layer, FVector2D((Size.X - FigureSize.X) * 0.5, Top + GlyphSize.Y * 0.62 - FigureSize.Y * 0.1 + 1.), Figure, FigureFont, Style.CInk3);
  } else {
    ShopPaint::Text(Layer, (Size - GlyphSize) * 0.5, GlyphText, GlyphFont, Tone.Ink);
  }
  return Layer.Layer;
}

FVector2D SShopStepButton::ComputeDesiredSize(float) const {
  const float Height = bSub ? Env->Vh(19.f, 2.05f, 23.f) : Env->IsLow() ? 19.f : Env->Vh(21.f, 2.3f, 26.f);
  return FVector2D(Width > 0.f ? Width : Env->Vw(27.f, 2.05f, 35.f), Height);
}

FReply SShopStepButton::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) {
  const FReply Reply = SCyberlaneControl::OnMouseButtonDown(Geometry, Event);
  if (bRepeats && bLit && IsEnabled() && Event.GetEffectingButton() == EKeys::LeftMouseButton) {
    // A repeating button takes its first step when it goes down and repeats while it is held.
    bActedOnPress = true;
    OnStep.ExecuteIfBound();
    Env->Hold.Begin(RowKey, IsUp());
  }
  return Reply;
}

FReply SShopStepButton::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) {
  const FReply Reply = SCyberlaneControl::OnMouseButtonUp(Geometry, Event);
  bActedOnPress = false;
  Env->Hold.End();
  return Reply;
}

void SShopStepButton::OnMouseCaptureLost(const FCaptureLostEvent& Event) {
  SCyberlaneControl::OnMouseCaptureLost(Event);
  bActedOnPress = false;
  Env->Hold.End();
}

void SShopStepButton::OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) {
  SCyberlaneControl::OnMouseEnter(Geometry, Event);
  bPointerOver = true;
  Float(true);
}

void SShopStepButton::OnMouseLeave(const FPointerEvent& Event) {
  SCyberlaneControl::OnMouseLeave(Event);
  bPointerOver = false;
  Float(HasKeyboardFocus());
}

FReply SShopStepButton::OnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event) {
  Float(true);
  return SCyberlaneControl::OnFocusReceived(Geometry, Event);
}

void SShopStepButton::OnFocusLost(const FFocusEvent& Event) {
  SCyberlaneControl::OnFocusLost(Event);
  Float(bPointerOver);
}

void SShopStepButton::Float(bool bShow) {
  FShopFloat& Floating = Env->Float;
  const bool bMine = Floating.Anchor.HasSameObject(this);
  // The sell lock's box explains a countdown; the pop names what an enabled − pays back.
  const bool bLockBox = LockedSeconds > 0 && !KeptLock.Get().IsEmpty();
  const bool bPop = !bLockBox && bLit && IsMinusLook() && !KeptPop.Get().IsEmpty();
  if (bShow && (bLockBox || bPop)) {
    if (!bMine) Floating.Since = RowControls::AppSeconds();
    Floating.Anchor = AsShared();
    Floating.Text = bLockBox ? KeptLock.Get() : KeptPop.Get();
    Floating.bLockBox = bLockBox;
    Floating.bAbove = bPopAbove;
  } else if (bMine) {
    Floating = FShopFloat();
  }
}

// ---- SShopStepPair

void SShopStepPair::Construct(const FArguments& InArgs) {
  Env = InArgs._Env;
  OnPlus = InArgs._OnPlus;
  constexpr float Gap = 4.f;
  ChildSlot[SNew(SHorizontalBox) +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap, 0.f)[
                SAssignNew(MinusButton, SShopStepButton).Env(Env).Glyph(EShopStepGlyph::Minus).IsSub(InArgs._IsSub).OnStep_Lambda([this] {
                  Env->Send(cl::view::ShopStep{RowKey, false, false});
                })] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
                SAssignNew(PlusButton, SShopStepButton).Env(Env).Glyph(EShopStepGlyph::Plus).IsSub(InArgs._IsSub).OnStep_Lambda([this] {
                  if (OnPlus.IsBound()) {
                    OnPlus.Execute();
                  } else {
                    Env->Send(cl::view::ShopStep{RowKey, true, false});
                  }
                })]];
}

void SShopStepPair::Set(const cl::view::ShopRow& Row, bool bRepeat, bool bOpensWhileLocked) {
  if (RowKey != Row.key) RowKey.assign(Row.key);
  // On a row whose minus sells or removes the whole thing neither button repeats (kept as the browser had it).
  const bool bRepeats = bRepeat && !Row.down.sells;
  MinusButton->Set(Row.down, RowKey, bRepeats);
  PlusButton->Set(Row.up, RowKey, bRepeats && !bOpensWhileLocked, bOpensWhileLocked);
}

void SShopStepPair::SetPopAbove(bool bAbove) {
  MinusButton->SetPopAbove(bAbove);
}

// ---- SShopRow

void SShopRow::BeginRow(FShopEnv& InEnv, const FShopRowOptions& Options) {
  ShopEnv = &InEnv;
  bSub = Options.bSub;
  bHover = Options.bHover;
  bClickToggles = Options.bClickToggles;
  const FShopPalette& P = FShopPalette::Get();
  BottomLine = Options.BottomLine.Get(bSub ? P.SubRowLine : P.LineSoft);
  HoveredBottomLine = Options.HoveredBottomLine.Get(BottomLine);
  LinePadding = Options.Padding.Get(bSub ? FMargin(4.f, 1.5f) : FMargin(InEnv.Vw(5.f, 0.48f, 8.f), InEnv.Vh(1.5f, 0.28f, 3.5f)));
  LineOpacity = Options.Opacity;
}

void SShopRow::ConstructRow(const TSharedRef<SWidget>& Line) {
  const FCyberlaneUiStyle& Style = ShopEnv->Style();
  const FMargin Padding = LinePadding;
  FShopBoxLook ErrorLook;
  ErrorLook.Fill = Style.CBadWash;
  ErrorLook.LeftLine = Style.CBad;
  ErrorLook.LeftLineWidth = RowControls::EdgeLine;
  ErrorLook.Round(2.f);
  ChildSlot[SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[SAssignNew(LineBox, SBox).Padding(Padding)[Line]] +
            SVerticalBox::Slot().AutoHeight().Padding(6.f, 2.f, 6.f, 4.f)[
                SAssignNew(ErrorBox, SShopBox).Look(ErrorLook).Padding(FMargin(8.f, 3.f)).Visibility(EVisibility::Collapsed)[
                    SAssignNew(ErrorText, SShopLabel).Font(Style.Text(11.f, 650)).ColorAndOpacity(Style.CBad).AutoWrapText(true)]]];
  if (LineOpacity < 1.f) SetRenderOpacity(LineOpacity);
}

void SShopRow::Update(const cl::view::ShopRow& Row) {
  if (RowKey != Row.key) RowKey.assign(Row.key);
  RowKind = Row.kind;
  bNavigable = Row.navigable;
  bActive = Row.active;
  bExpandable = Row.expandable;
  bExpanded = Row.expanded;
  bUpTakeable = Row.up.exists && Row.up.lock.empty();
  bDownTakeable = Row.down.exists && Row.down.lock.empty();
  bInspectable = !Row.inspector.title.empty();
  NoticeAt = Row.notice.at;
  NoticeText.Set(Row.notice.text);
  if (NoticeKind != Row.notice.kind || Row.notice.kind == cl::view::RowNotice::Kind::Error) {
    NoticeKind = Row.notice.kind;
    const bool bError = NoticeKind == cl::view::RowNotice::Kind::Error;
    if (bError) ErrorText->Show(Row.notice.text);
    ErrorBox->SetVisibility(bError ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
  }
  Show(Row);
}

void SShopRow::OnPlusKey() {
  if (bUpTakeable) {
    SendStep(true);
  } else if (bExpandable && !bExpanded) {
    SendToggle();
  }
}

void SShopRow::OnMinusKey() {
  if (bDownTakeable) SendStep(false);
}

FSlateFontInfo SShopRow::NameFont(bool bDim) const {
  const FCyberlaneUiStyle& Style = ShopEnv->Style();
  return bSub ? Style.Text(ShopEnv->Vw(10.5f, 0.74f, 12.5f), 600) : Style.Text(ShopEnv->Vw(11.5f, 0.86f, 14.5f), bDim ? 550 : 650);
}

FSlateFontInfo SShopRow::SecondLineFont() const {
  const FCyberlaneUiStyle& Style = ShopEnv->Style();
  return bSub ? Style.Text(ShopEnv->Vw(9.5f, 0.68f, 11.f), 550) : Style.Text(ShopEnv->Vw(10.f, 0.7f, 12.f));
}

TSharedRef<SShopLabel> SShopRow::MakeName(bool bDim) const {
  const FCyberlaneUiStyle& Style = ShopEnv->Style();
  return SShopLabel::Line(NameFont(bDim), bDim ? Style.CInk2 : Style.CInk);
}

TSharedRef<SShopLabel> SShopRow::MakeSecondLine() const {
  const TSharedRef<SShopLabel> Line = SShopLabel::Line(SecondLineFont(), bSub ? FShopPalette::Get().SubText : ShopEnv->Style().CInk2);
  Line->CollapseWhenEmpty(true);
  return Line;
}

TSharedRef<SWidget> SShopRow::MakeIdent(const TSharedRef<SWidget>& Name, const TSharedRef<SWidget>& Second) const {
  return SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Name] + SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)[Second];
}

float SShopRow::Gap() const {
  return ShopEnv->Vw(6.f, 0.55f, 10.f);
}

TSharedRef<SWidget> SShopRow::MakeKeyCap(TSharedPtr<SShopLabel>& OutLabel, bool bQuiet) const {
  const FShopPalette& P = FShopPalette::Get();
  const FCyberlaneUiStyle& Style = ShopEnv->Style();
  const float Side = ShopEnv->Vw(20.f, 1.45f, 24.f);
  FShopBoxLook Cap;
  Cap.Fill = P.Inset;
  Cap.Border = bQuiet ? P.Line : P.Rim;
  Cap.Round(3.f);
  return SNew(SBox).WidthOverride(Side).HeightOverride(Side)[
      SNew(SShopBox).Look(Cap).HAlign(HAlign_Center).VAlign(VAlign_Center)[
          SAssignNew(OutLabel, SShopLabel).Font(Style.Mono(ShopEnv->Vw(10.f, 0.72f, 12.f), 800)).ColorAndOpacity(bQuiet ? Style.CInk2 : Style.CInk)]];
}

void SShopRow::SendStep(bool bUp) const {
  ShopEnv->Send(cl::view::ShopStep{RowKey, bUp, false});
}

void SShopRow::SendToggle() const {
  ShopEnv->Send(cl::view::ShopRowToggle{RowKey});
}

void SShopRow::SendChoice(const std::string& Id) const {
  ShopEnv->Send(cl::view::ShopRowChoice{RowKey, Id});
}

int32 SShopRow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
  using EKind = cl::view::RowNotice::Kind;
  const FShopPalette& P = FShopPalette::Get();
  const FCyberlaneUiStyle& Style = ShopEnv->Style();
  const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
  const ShopPaint::FPaint Under{OutDrawElements, LayerId, AllottedGeometry, Opacity};
  const ShopPaint::FPaint Lines{OutDrawElements, LayerId + 1, AllottedGeometry, Opacity};
  // The row's own box is its line; the error box under it is not part of it.
  const FVector2D Size(AllottedGeometry.GetLocalSize().X, LineBox->GetDesiredSize().Y);
  const FSlateRect Rect(0.f, 0.f, Size.X, Size.Y);

  if (bHover) {
    const float Moved = static_cast<float>(FMath::Clamp((RowControls::AppSeconds() - HoverChangedAt) / RowControls::HoverSeconds, 0., 1.));
    const float Share = bPointerOver ? Moved : 1.f - Moved;
    if (Share > 0.f) ShopPaint::Box(Under, Rect, P.RowHover.CopyWithNewOpacity(P.RowHover.A * Share), FLinearColor::Transparent, 0.f, RowControls::RowRadius);
  }
  if (bFocusInside) ShopPaint::Box(Under, Rect, P.FocusFill, FLinearColor::Transparent, 0.f, RowControls::RowRadius);

  // The flash of a purchase or a sale fades over 1.4 s from the notice's time on the display clock.
  const bool bBuy = NoticeKind == EKind::Buy, bSell = NoticeKind == EKind::Sell;
  const double Since = ShopEnv->Now - NoticeAt;
  float Flash = 0.f;
  if ((bBuy || bSell) && Since >= 0. && Since < RowControls::FlashSeconds) {
    Flash = 1.f - Style.Ease(static_cast<float>(Since / RowControls::FlashSeconds));
    const FLinearColor& Wash = bBuy ? P.FlashBuy : P.FlashSell;
    ShopPaint::Box(Under, Rect, Wash.CopyWithNewOpacity(Wash.A * Flash), FLinearColor::Transparent, 0.f, RowControls::RowRadius);
  }

  const FLinearColor& Bottom = HeadLine.A > 0.f ? HeadLine : bPointerOver ? HoveredBottomLine : BottomLine;
  ShopPaint::HLine(Lines, 0.f, Size.Y - 1.f, Size.X, Bottom);
  if (NoticeKind == EKind::Error) {
    ShopPaint::VLine(Lines, 0.f, 0.f, Size.Y, Style.CBad, RowControls::EdgeLine);
  } else if (Flash > 0.f) {
    const FLinearColor& Edge = bBuy ? Style.CGold : Style.COk;
    ShopPaint::VLine(Lines, 0.f, 0.f, Size.Y, Edge.CopyWithNewOpacity(Flash), RowControls::EdgeLine);
  } else if (bFocusInside) {
    ShopPaint::VLine(Lines, 0.f, 0.f, Size.Y, Style.TerminalBlue, RowControls::EdgeLine);
  }
  int32 Top = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
  // The ring lies over the row's parts: a pill fills its whole row.
  if (bFocusRing) {
    ++Top;
    ShopPaint::FocusRing({OutDrawElements, Top, AllottedGeometry, Opacity}, Rect, Style, 2.f, RowControls::RowRadius);
  }

  // The badge: fully there for 72 % of 1.7 s, then fading while it rises 4 px.
  if ((bBuy || bSell) && Since >= 0. && Since < RowControls::BadgeSeconds && !NoticeText.Get().IsEmpty()) {
    const double Share = Since / RowControls::BadgeSeconds;
    const float Leaving = Share <= RowControls::BadgeHeldShare ? 0.f : static_cast<float>((Share - RowControls::BadgeHeldShare) / (1. - RowControls::BadgeHeldShare));
    const FSlateFontInfo Font = Style.Mono(10.f, 700);
    const FString Label = NoticeText.Get().ToString();
    const FVector2D TextSize = ShopPaint::Measure(Label, Font);
    constexpr float PadX = 6.f, PadY = 1.f, RightIn = 6.f, Above = 7.f;
    const FVector2D BadgeSize(TextSize.X + 2. * PadX, TextSize.Y + 2. * PadY);
    const FVector2D At(Size.X - RightIn - BadgeSize.X, -Above - RowControls::BadgeRise * Leaving);
    const ShopPaint::FPaint Badge{OutDrawElements, Top + 1, AllottedGeometry, Opacity * (1.f - Leaving)};
    const FLinearColor& Ink = bBuy ? Style.CGold : Style.COk;
    ShopPaint::Box(Badge, FSlateRect(At.X, At.Y, At.X + BadgeSize.X, At.Y + BadgeSize.Y), bBuy ? P.BadgeBuyFill : P.BadgeSellFill, Ink, 1.f, 2.f);
    const ShopPaint::FPaint BadgeText{OutDrawElements, Top + 2, AllottedGeometry, Badge.Opacity};
    ShopPaint::Text(BadgeText, At + FVector2D(PadX, PadY), Label, Font, Ink);
    Top += 2;
  }
  return Top;
}

void SShopRow::OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) {
  SCompoundWidget::OnMouseEnter(Geometry, Event);
  bPointerOver = true;
  HoverChangedAt = RowControls::AppSeconds();
  if (bInspectable) ShopEnv->Inspect(RowKey, Panel);
}

void SShopRow::OnMouseLeave(const FPointerEvent& Event) {
  SCompoundWidget::OnMouseLeave(Event);
  bPointerOver = false;
  HoverChangedAt = RowControls::AppSeconds();
  if (!bFocusInside) ShopEnv->InspectNone(RowKey);
}

FReply SShopRow::OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event) {
  // A press on the row gives it the cursor; a press on a button, chip or field inside it never arrives here.
  if (Event.GetEffectingButton() == EKeys::LeftMouseButton) {
    if (bNavigable) ShopEnv->MoveCursor(cl::view::ShopFocusRow{RowKey}, true);
    if (bClickToggles && bExpandable) SendToggle();
  }
  return FReply::Handled();
}

FReply SShopRow::OnMouseButtonUp(const FGeometry&, const FPointerEvent&) {
  return FReply::Handled();
}

FReply SShopRow::OnKeyDown(const FGeometry&, const FKeyEvent& Event) {
  // The cursor keys, for the focus on the row or on a control inside it (a field or a select inside keeps its keys:
  // their events end there and never come up to the row).
  const FKey Key = Event.GetKey();
  const auto Navigate = [this](int32 Delta, bool bToStart, bool bToEnd) {
    ShopEnv->MoveCursor(cl::view::ShopNavigate{Delta, bToStart, bToEnd}, false);
    // Home and End also scroll the list the row is in to that end.
    if (bToStart || bToEnd) {
      ShopEnv->ListEndOf = RowKey;
      ShopEnv->bListToEnd = bToEnd;
    }
    return FReply::Handled();
  };
  constexpr int32 PageRows = 6;
  if (Key == EKeys::Down) return Navigate(1, false, false);
  if (Key == EKeys::Up) return Navigate(-1, false, false);
  if (Key == EKeys::PageDown) return Navigate(PageRows, false, false);
  if (Key == EKeys::PageUp) return Navigate(-PageRows, false, false);
  if (Key == EKeys::Home) return Navigate(0, true, false);
  if (Key == EKeys::End) return Navigate(0, false, true);
  if (Key == EKeys::Right) {
    if (bExpandable && !bExpanded) SendToggle();
    return FReply::Handled();
  }
  if (Key == EKeys::Left) {
    if (bExpanded) SendToggle();
    return FReply::Handled();
  }
  if ((Key == EKeys::Enter || Key == EKeys::SpaceBar) && HasKeyboardFocus()) {
    if (bExpandable) {
      SendToggle();
    } else {
      OnPlusKey();
    }
    return FReply::Handled();
  }
  return FReply::Unhandled();
}

FReply SShopRow::OnKeyChar(const FGeometry&, const FCharacterEvent& Event) {
  // By the character typed, so that + and − are where the player's layout has them (and the numpad's count).
  switch (Event.GetCharacter()) {
    case TEXT('+'):
    case TEXT('='):
      OnPlusKey();
      return FReply::Handled();
    case TEXT('-'):
    case TEXT('_'):
      OnMinusKey();
      return FReply::Handled();
    default:
      return FReply::Unhandled();
  }
}

void SShopRow::OnFocusChanging(const FWeakWidgetPath&, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent) {
  const bool bInside = NewWidgetPath.IsValid() && NewWidgetPath.ContainsWidget(this);
  const bool bOnRow = bInside && &NewWidgetPath.GetLastWidget().Get() == this;
  bFocusRing = bOnRow && InFocusEvent.GetCause() != EFocusCause::Mouse;
  if (bInside == bFocusInside) return;
  bFocusInside = bInside;
  if (bInside && bInspectable) {
    ShopEnv->Inspect(RowKey, Panel);
  } else if (!bInside && !bPointerOver) {
    ShopEnv->InspectNone(RowKey);
  }
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneShopHoldTest, "Cyberlane.UI.Shop.Hold",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Hold to repeat by the sheet's rules: the first repeat 380 ms after the press, then one every 140 ms; nothing while a
// purchase is pending and one step at once when it settles; the hold ends on a lock, a sale, a failed purchase, a
// vanished row and a closed shop.
bool FCyberlaneShopHoldTest::RunTest(const FString&) {
  using namespace cl::view;
  int32 Sent = 0;
  bool bAllRepeats = true;
  FCyberlaneUiContext Context;
  Context.Hooks.Send = [&](const Intent& Sending) {
    const ShopStep* Step = std::get_if<ShopStep>(&Sending);
    bAllRepeats &= Step && Step->repeat && Step->up && Step->row == "stat:weapon";
    ++Sent;
  };
  ShopRow Row;
  Row.key = "stat:weapon";
  Row.kind = RowKind::Stat;
  Row.up.exists = true;
  Frame Tick;
  Tick.shop.open = true;
  Tick.shop.body = List<ShopRow>(&Row, 1);
  Tick.delta = 0.01;
  FShopHold Hold;
  const auto Run = [&](int32 Frames) {
    for (int32 Index = 0; Index < Frames; ++Index) Hold.Step(Tick, Context);
  };

  Hold.Begin("stat:weapon", true);
  Run(37);
  TestEqual(TEXT("nothing before 380 ms"), Sent, 0);
  Run(2);
  TestEqual(TEXT("the first repeat at 380 ms"), Sent, 1);
  Run(14 * 3 + 2);
  TestEqual(TEXT("one every 140 ms"), Sent, 4);
  TestTrue(TEXT("every send is a repeat of the held step"), bAllRepeats);

  // A purchase on its way: the timer runs, nothing is sent; when it settles one step goes out at once.
  Tick.shop.checkout.phase = CheckoutPhase::Commit;
  Row.up.lock = "Pending";
  Run(40);
  TestEqual(TEXT("nothing while a purchase is pending"), Sent, 4);
  Tick.shop.checkout.phase = CheckoutPhase::Idle;
  Row.up.lock = {};
  Run(1);
  TestEqual(TEXT("one step at once when the purchase settles"), Sent, 5);
  TestTrue(TEXT("still held"), Hold.IsHeld());

  // Short of Credits while nothing is pending ends the hold.
  Row.up.lock = "Need 20 CR";
  Run(1);
  TestFalse(TEXT("a lock ends the hold"), Hold.IsHeld());
  Row.up.lock = {};

  // The step turned into a sale.
  Hold.Begin("stat:weapon", true);
  Row.down.sells = true;
  Run(1);
  TestFalse(TEXT("a step that became a sale ends the hold"), Hold.IsHeld());
  Row.down.sells = false;

  // The purchase the hold made failed.
  Hold.Begin("stat:weapon", true);
  Tick.shop.checkout.phase = CheckoutPhase::Commit;
  Run(1);
  Tick.shop.checkout.phase = CheckoutPhase::Idle;
  Tick.shop.checkout.bad = true;
  Run(1);
  TestFalse(TEXT("a failed purchase ends the hold"), Hold.IsHeld());
  Tick.shop.checkout.bad = false;

  // The row is gone; the shop closed.
  Hold.Begin("stat:armour", true);
  Run(1);
  TestFalse(TEXT("a vanished row ends the hold"), Hold.IsHeld());
  Hold.Begin("stat:weapon", true);
  Tick.shop.open = false;
  Run(1);
  TestFalse(TEXT("a closed shop ends the hold"), Hold.IsHeld());
  TestEqual(TEXT("no send after the hold ended"), Sent, 5);
  return true;
}
#endif
