// The sheet's right column (SheetSplit.h): Programs above Passives, the grip between them, the player's share kept
// in the game's user settings.
// Design: docs/unreal/modules/ui/shop.md, section "The sheet grid" ("The split between Programs and Passives").
#include "SheetSplit.h"

#include "Common/STooltip.h"
#include "Misc/ConfigCacheIni.h"
#include "ShopPaint.h"
#include "Widgets/SLeafWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneSheetSplit, Log, All);

namespace SheetSplit {
namespace {
// The store: the game's user settings file, beside the graphics choice ([Cyberlane], CyberlaneSettings/Private/Store.cpp).
const TCHAR* const Section = TEXT("CyberlaneInterface");
const TCHAR* const ShareKey = TEXT("ShopPassivesShare");
// No stored share is taken outside these, whatever the file says; the column's own least heights are narrower.
constexpr float LeastShare = 0.1f, MostShare = 0.9f;
constexpr float LeastPanelShare = 0.3f;

// ---- The grip: a bar as high as the gap that takes the pointer; a short pill in its middle shows where to hold.
class SGrip final : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SGrip) : _Env(nullptr), _Owner(nullptr), _Height(12.f) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  SLATE_ARGUMENT(SSheetSplit*, Owner)
  SLATE_ARGUMENT(float, Height)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    Env = InArgs._Env;
    Owner = InArgs._Owner;
    Height = InArgs._Height;
    SetCursor(EMouseCursor::ResizeUpDown);
    SetCanTick(false);
    CyberlaneTooltip::SetText(*this, Hint());
  }

private:
  static FText Hint() { return FText::FromString(TEXT("Drag to give Programs or Passives more room · double-click for the default")); }

private:
  virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(0., Height); }
  virtual int32 OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId,
                        const FWidgetStyle& InWidgetStyle, bool) const override {
    const FShopPalette& P = FShopPalette::Get();
    const FCyberlaneUiStyle& Style = Env->Style();
    const ShopPaint::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A};
    const FVector2D Size = AllottedGeometry.GetLocalSize();
    const bool bDragging = HasMouseCapture();
    const bool bLit = bDragging || IsHovered();
    constexpr float PillWidth = 56.f, PillHeight = 4.f, LitWidth = 88.f;
    const float Width = FMath::Min(bLit ? LitWidth : PillWidth, static_cast<float>(Size.X));
    const float Left = (static_cast<float>(Size.X) - Width) * 0.5f, Top = (static_cast<float>(Size.Y) - PillHeight) * 0.5f;
    // Lit, a hairline runs over the whole width: the edge that moves.
    if (bLit) ShopPaint::HLine(Paint, 0.f, static_cast<float>(Size.Y) * 0.5f - 0.5f, static_cast<float>(Size.X), P.RimSoft);
    ShopPaint::Box(Paint, FSlateRect(Left, Top, Left + Width, Top + PillHeight), bDragging ? Style.CAccent : bLit ? P.RimHi : P.PanelRim, FLinearColor::Transparent, 0.f,
                   PillHeight * 0.5f);
    return LayerId;
  }
  virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override {
    if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
    // Where in the grip the pointer took it: the grip keeps that distance to the pointer.
    HeldAt = Event.GetScreenSpacePosition().Y - (Geometry.GetAbsolutePosition().Y + Geometry.GetAbsoluteSize().Y * 0.5);
    // The hint has done its work once the grip is held: it would stand over the panels while they move.
    CyberlaneTooltip::SetText(*this, FText::GetEmpty());
    Invalidate(EInvalidateWidgetReason::Paint);
    return FReply::Handled().CaptureMouse(AsShared());
  }
  virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent& Event) override {
    if (!HasMouseCapture()) return FReply::Unhandled();
    Owner->DragTo(static_cast<float>(Event.GetScreenSpacePosition().Y - HeldAt));
    return FReply::Handled();
  }
  virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event) override {
    if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !HasMouseCapture()) return FReply::Unhandled();
    Owner->Keep();
    CyberlaneTooltip::SetText(*this, Hint());
    Invalidate(EInvalidateWidgetReason::Paint);
    return FReply::Handled().ReleaseMouseCapture();
  }
  virtual FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent& Event) override {
    if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
    Owner->Reset();
    return FReply::Handled();
  }
  virtual void OnMouseCaptureLost(const FCaptureLostEvent&) override {
    // The window went away under a held grip (alt-tab, the shop closed): what was reached counts.
    Owner->Keep();
    CyberlaneTooltip::SetText(*this, Hint());
    Invalidate(EInvalidateWidgetReason::Paint);
  }
  virtual void OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override {
    SLeafWidget::OnMouseEnter(Geometry, Event);
    Invalidate(EInvalidateWidgetReason::Paint);
  }
  virtual void OnMouseLeave(const FPointerEvent& Event) override {
    SLeafWidget::OnMouseLeave(Event);
    Invalidate(EInvalidateWidgetReason::Paint);
  }

  FShopEnv* Env = nullptr;
  SSheetSplit* Owner = nullptr;
  float Height = 12.f;
  double HeldAt = 0.;
};
}  // namespace

float StoredShare() {
  float Share = DefaultShare;
  // Stored text is somebody else's: a share that is no share is left out.
  if (!GConfig || !GConfig->GetFloat(Section, ShareKey, Share, GGameUserSettingsIni) || !FMath::IsFinite(Share)) return DefaultShare;
  return FMath::Clamp(Share, LeastShare, MostShare);
}

void StoreShare(float Share) {
  if (!GConfig) return;
  float Stored = 0.f;
  const bool bHas = GConfig->GetFloat(Section, ShareKey, Stored, GGameUserSettingsIni);
  if (FMath::IsNearlyEqual(Share, DefaultShare, 1.e-4f)) {
    if (!bHas) return;
    GConfig->RemoveKey(Section, ShareKey, GGameUserSettingsIni);
  } else {
    if (bHas && FMath::IsNearlyEqual(Share, Stored, 1.e-4f)) return;
    GConfig->SetFloat(Section, ShareKey, Share, GGameUserSettingsIni);
  }
  GConfig->Flush(false, GGameUserSettingsIni);
  UE_LOG(LogCyberlaneSheetSplit, Display, TEXT("CYBERLANE shop: the Passives panel's share of its column is %.4f, kept in the user settings"), Share);
}

float LeastPanel(float Shared, float MinPanel) {
  return FMath::Min(MinPanel, Shared * LeastPanelShare);
}

float ClampShare(float Share, float Shared, float MinPanel) {
  if (Shared <= 0.f) return Share;
  const float Least = LeastPanel(Shared, MinPanel) / Shared;
  return FMath::Clamp(Share, Least, 1.f - Least);
}
}  // namespace SheetSplit

void SSheetSplit::Construct(const FArguments& InArgs) {
  Env = InArgs._Env;
  Gap = InArgs._Gap;
  // The least panel: its head and three rows of a Program or of the passives on offer.
  MinPanel = Env->Vh(150.f, 16.5f, 212.f);
  Wanted = ShareNow = SheetSplit::StoredShare();
  const TSharedRef<SWidget> Grip = SNew(SheetSplit::SGrip).Env(Env).Owner(this).Height(Gap);
  ChildSlot[SNew(SVerticalBox) + SVerticalBox::Slot().FillHeight(1.f - ShareNow).Expose(TopSlot)[InArgs._Top.Widget] + SVerticalBox::Slot().AutoHeight()[Grip] +
            SVerticalBox::Slot().FillHeight(ShareNow).Expose(BottomSlot)[InArgs._Bottom.Widget]];
}

void SSheetSplit::Apply(float Share) {
  if (Share == ShareNow) return;
  ShareNow = Share;
  TopSlot->SetFillHeight(1.f - Share);
  BottomSlot->SetFillHeight(Share);
}

void SSheetSplit::DragTo(float AbsoluteY) {
  const FGeometry& Geometry = GetCachedGeometry();
  const float Shared = static_cast<float>(Geometry.GetLocalSize().Y) - Gap;
  if (Shared <= 0.f) return;
  // The grip's middle in the column's own units; the bottom panel is what lies under the grip.
  const float Middle = static_cast<float>(Geometry.AbsoluteToLocal(FVector2D(Geometry.GetAbsolutePosition().X, AbsoluteY)).Y);
  Wanted = SheetSplit::ClampShare(1.f - (Middle - Gap * 0.5f) / Shared, Shared, MinPanel);
  Apply(Wanted);
}

void SSheetSplit::Keep() const {
  SheetSplit::StoreShare(Wanted);
}

void SSheetSplit::Reset() {
  Wanted = SheetSplit::DefaultShare;
  Apply(SheetSplit::ClampShare(Wanted, static_cast<float>(GetCachedGeometry().GetLocalSize().Y) - Gap, MinPanel));
  Keep();
}

void SSheetSplit::Tick(const FGeometry& AllottedGeometry, const double, const float) {
  // The column's height is known only when it is laid out: the share the player wanted is held to its least heights.
  Apply(SheetSplit::ClampShare(Wanted, static_cast<float>(AllottedGeometry.GetLocalSize().Y) - Gap, MinPanel));
}
