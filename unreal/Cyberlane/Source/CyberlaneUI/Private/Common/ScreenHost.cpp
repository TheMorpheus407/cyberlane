// Screen host and shared UI context from docs/unreal/modules/ui/tokens.md, section ScreenHost.
// Browser reference: packages/client/src/game/game.ts:578-589 and 1978-1985.
#include "ScreenHost.h"

#include "CyberlaneScreenRegistry.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "CyberlaneUILog.h"
#include "CyberlaneWords.h"
#include "UiBrushes.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"

namespace ScreenHost {
constexpr double DefaultCameraDistance = 24.0;
constexpr int32 ViewportZOrder = 0;

static void SetFrame(FCyberlaneUiContext& Context, const cl::view::Frame& Frame, FVector2D Viewport) {
  Context.Frame = &Frame;
  Context.Viewport = Viewport;
  Context.Style = &FCyberlaneUiStyle::Get();
  const double Distance = Context.CameraDistance();
  Context.Scale.Update(Viewport, Distance);
}
}  // namespace ScreenHost

void FCyberlaneScreenHost::Start(UWorld& World) {
  UGameViewportClient* Client = World.GetGameViewport();
  const uint32 Revision = CyberlaneWords::Revision();
  if (Root && Client && Client == Viewport.Get() && WordsRevision == Revision) {
    return;
  }
  Stop();
  if (!Client) {
    return;
  }

  Viewport = Client;
  WordsRevision = Revision;
  Ctx.Style = &FCyberlaneUiStyle::Get();
  // Nothing loads inside a paint: the brushes' pictures now.
  CyberlaneUiBrushes::Load();
  Root = SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible);
  const FCyberlaneScreenRegistry& Registry = CyberlaneScreenRegistry();
  TArray<FName> Ids = Registry.Ids();
  Ids.Sort([&Registry](FName A, FName B) {
    const int32 LayerA = Registry.Find(A)->Layer;
    const int32 LayerB = Registry.Find(B)->Layer;
    return LayerA == LayerB ? A.LexicalLess(B) : LayerA < LayerB;
  });

  Screens.Reserve(Ids.Num());
  for (FName Id : Ids) {
    const TSharedRef<SWidget> Screen = Registry.Find(Id)->Make(Ctx);
    // The host gates the slot; the screen keeps its own visibility binding.
    const TSharedRef<SBox> SlotContent = SNew(SBox).Visibility(EVisibility::Collapsed)[Screen];
    Root->AddSlot()[SlotContent];
    Screens.Emplace(Id, Screen);
  }
  Client->AddViewportWidgetContent(Root.ToSharedRef(), ScreenHost::ViewportZOrder);
}

void FCyberlaneScreenHost::Stop() {
  if (UGameViewportClient* Client = Viewport.Get(); Client && Root) {
    Client->RemoveViewportWidgetContent(Root.ToSharedRef());
  }
  Root.Reset();
  Screens.Reset();
  bSaidGround = false;
  Viewport.Reset();
}

void FCyberlaneScreenHost::Apply(const cl::view::Frame& Frame) {
  FVector2D Size = Ctx.Viewport;
  if (Root) {
    Size = Root->GetCachedGeometry().GetLocalSize();
    if (Size.X <= 0 || Size.Y <= 0) {
      // The first Apply can precede the overlay's first layout.
      if (UGameViewportClient* Client = Viewport.Get()) {
        Client->GetViewportSize(Size);
        Size /= Client->GetDPIScale();
      }
    }
  }
  ScreenHost::SetFrame(Ctx, Frame, Size);
  if (Root && Root->GetCachedGeometry().GetLocalSize().X > 0) {
    // For whoever checks the interface's scale: one Slate unit should be one CSS pixel of the sheets. Said again
    // whenever size or scale change: the first frame lays out before the viewport's geometry carries the window's
    // DPI and reads twice the scale the interface is drawn at from then on.
    static FVector2D SaidSize = FVector2D::ZeroVector;
    static float SaidScale = 0.f;
    const float Scale = Root->GetCachedGeometry().Scale;
    if (!bSaidGround || Size != SaidSize || Scale != SaidScale) {
      bSaidGround = true;
      SaidSize = Size;
      SaidScale = Scale;
      UE_LOG(LogCyberlaneUI, Display, TEXT("CYBERLANE interface: %d screens on %.0f x %.0f Slate units, %.3f device pixels per unit"), Screens.Num(), Size.X, Size.Y, Scale);
    }
  }
  if (Frame.screen != cl::view::Screen::Home && Frame.screen != cl::view::Screen::Room) {
    Ctx.MenuEntry = NAME_None;
  }
  if (Frame.screen != cl::view::Screen::Match) {
    Ctx.Open = {};
  } else if (Frame.shop.open) {
    Ctx.Open.bHelp = false;
  }

  if (Root) {
    const FCyberlaneScreenRegistry& Registry = CyberlaneScreenRegistry();
    FChildren* Slots = Root->GetChildren();
    for (int32 Index = 0; Index < Screens.Num(); ++Index) {
      const auto& Screen = Screens[Index];
      const FCyberlaneScreenEntry* Entry = Registry.Find(Screen.Key);
      const bool bShown = Entry->Shown(Frame);
      // While a match loads, its HUD stands behind the loading card and under the countdown (Hud/HudElement.cpp,
      // InMatch) and takes no pointer, as the field takes no orders before the clock runs: only the loading's own
      // screens (the card and the countdown, layers from 100) are touched.
      const bool bHands = Frame.screen != cl::view::Screen::Loading || Entry->Layer >= 100;
      Slots->GetChildAt(Index)->SetVisibility(!bShown ? EVisibility::Collapsed : bHands ? EVisibility::SelfHitTestInvisible : EVisibility::HitTestInvisible);
      // The screens update here, after the open states are corrected and while the context holds the frame.
      if (bShown && Entry->Update) {
        Entry->Update(*Screen.Value, Ctx);
      }
    }
    Root->Invalidate(EInvalidateWidgetReason::Paint);
  }
  Ctx.Frame = nullptr;
}

// CyberlaneGame calls this at the "help, script panel" step of its Escape cascade.
bool FCyberlaneScreenHost::CloseOnEscape() {
  if (Ctx.Open.bHelp) {
    Ctx.Open.bHelp = false;
    return true;
  }
  if (Ctx.Open.bScriptPanel) {
    Ctx.Open.bScriptPanel = false;
    return true;
  }
  return false;
}

FCyberlaneUiContext& FCyberlaneScreenHost::Context() {
  return Ctx;
}

void FCyberlaneUiContext::Send(const cl::view::Intent& Intent) const {
  if (Hooks.Send) {
    Hooks.Send(Intent);
  }
}

bool FCyberlaneUiContext::ScreenOf(double MapX, double Height, double MapY, FVector2D& OutScreen) const {
  return Hooks.ScreenOf && Hooks.ScreenOf(MapX, Height, MapY, OutScreen);
}

double FCyberlaneUiContext::CameraDistance() const {
  return Hooks.CameraDistance ? Hooks.CameraDistance() : ScreenHost::DefaultCameraDistance;
}

TArray<FVector2D> FCyberlaneUiContext::CameraFootprint() const {
  return Hooks.CameraFootprint ? Hooks.CameraFootprint() : TArray<FVector2D>{};
}

void FCyberlaneUiContext::LookAt(double MapX, double MapY) const {
  if (Hooks.LookAt) {
    Hooks.LookAt(MapX, MapY);
  }
}

bool FCyberlaneUiContext::MouseHeld() const {
  return !Hooks.MouseHeld || Hooks.MouseHeld();
}

FCyberlaneUiContext FCyberlaneUiContext::ForPicture(const cl::view::Frame& PictureFrame, FVector2D PictureViewport) {
  FCyberlaneUiContext Picture;
  ScreenHost::SetFrame(Picture, PictureFrame, PictureViewport);
  return Picture;
}
