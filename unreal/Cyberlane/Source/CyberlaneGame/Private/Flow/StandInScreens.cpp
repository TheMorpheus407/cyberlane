#include "CyberlaneCoords.h"
#include "CyberlaneClientSubsystem.h"
#include "CyberlaneMatchSubsystem.h"
#include "CyberlanePlayerController.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Input/MatchInput.h"
#include "CyberlaneCameraRig.h"
#include "Input/PointerHold.h"
#include "Input/PointerTrace.h"

using namespace cl::view;

ACyberlanePlayerController::ACyberlanePlayerController() {
  bShowMouseCursor = true;
  bEnableClickEvents = false;
  bEnableMouseOverEvents = false;
}

bool ACyberlanePlayerController::InputKey(const FInputKeyEventArgs& Params) {
  if (UCyberlaneMatchSubsystem* Match = GetWorld()->GetSubsystem<UCyberlaneMatchSubsystem>()) {
    if (Params.Event == IE_Pressed || Params.Event == IE_Released) {
      // The wheel arrives as two keys; one notch away from the ground is +1 (camera.ts: sign(deltaY) x 1.2 m).
      if (Params.Key == EKeys::MouseScrollDown) { if (Params.Event == IE_Pressed) Match->Input().Wheel(1.f); }
      else if (Params.Key == EKeys::MouseScrollUp) { if (Params.Event == IE_Pressed) Match->Input().Wheel(-1.f); }
      else Match->Input().Key(Params.Key, Params.Event == IE_Pressed);
    }
  }
  return Super::InputKey(Params);
}

void ACyberlanePlayerController::PlayerTick(float DeltaTime) {
  Super::PlayerTick(DeltaTime);
  UCyberlaneMatchSubsystem* Match = GetWorld()->GetSubsystem<UCyberlaneMatchSubsystem>();
  if (!Match || !GEngine || !GEngine->GameViewport) return;
  // The pointer is held in the window while a match is played and nothing is open over it (the browser's
  // mouseCapture: there by pointer lock and a drawn cursor, here by the window's own confinement; the cursor is
  // the system's). Clicks capture only while a button is down, so that the cursor never disappears. The hold itself
  // is CyberlanePointerHold's, every frame (on Linux the engine's lock held it in the wrong rectangle).
  const bool bHold = Match->WantsPointerHeld();
  if (bHold != bHeld) {
    bHeld = bHold;
    GEngine->GameViewport->SetMouseCaptureMode(EMouseCaptureMode::CaptureDuringMouseDown);
    GEngine->GameViewport->SetHideCursorDuringCapture(false);
    UE_LOG(LogTemp, Display, TEXT("CYBERLANE pointer %s"), bHold ? TEXT("held in the window") : TEXT("free"));
  }
  CyberlanePointerHold::Apply(*GEngine->GameViewport, bHold);
  if (Match->IsScripted()) return;
  FVector2D Size;
  GEngine->GameViewport->GetViewportSize(Size);
  float X = 0, Y = 0;
  // Another program in front: the pointer counts as outside (no edge pan, no hover), as the browser's did without its
  // pointer lock. X keeps reporting the pointer's last pixel in the window while it is over another program's window.
  const bool bInside = GetMousePosition(X, Y) && CyberlanePointerHold::InFront(*GEngine->GameViewport);
  if (CyberlanePointerTrace::IsOn()) {
    const ACyberlaneCameraRig* Rig = Match->Rig();
    CyberlanePointerTrace::NoteFrame(bHold, FVector2D(X, Y), Size, bInside, Match->Input().Pan, Rig ? FVector2D(Rig->FocusX, Rig->FocusY) : FVector2D::ZeroVector,
                                     CyberlanePointerHold::Describe(*GEngine->GameViewport));
  }
  Match->Input().Pointer(FVector2D(X, Y), Size, bInside);
}

void ACyberlaneStandInHUD::DrawHUD() {
  Super::DrawHUD();
  const UCyberlaneClientSubsystem* Client = GetGameInstance() ? GetGameInstance()->GetSubsystem<UCyberlaneClientSubsystem>() : nullptr;
  UCyberlaneMatchSubsystem* Match = GetWorld()->GetSubsystem<UCyberlaneMatchSubsystem>();
  if (!Client || !Client->HasClient() || !Match || !Canvas) return;
  const Frame& F = Client->Frame();
  const FCyberlaneMatchInput& Input = Match->Input();
  UFont* Font = GEngine->GetLargeFont();
  const float W = Canvas->ClipX, H = Canvas->ClipY, S = FMath::Max(1.f, H / 720.f);
  const auto Line = [&](const FString& Text, float Y, float Scale = 1.6f, FLinearColor Colour = FLinearColor::White) {
    float Tw = 0, Th = 0;
    GetTextSize(Text, Tw, Th, Font, Scale * S);
    DrawText(Text, Colour, (W - Tw) / 2, Y * S, Font, Scale * S);
  };
  const auto Wide = [](Text Value) { return FString(UTF8_TO_TCHAR(std::string(Value).c_str())); };
  const auto Veil = [&](float Alpha) { DrawRect(FLinearColor(0.01f, 0.012f, 0.02f, Alpha), 0, 0, W, H); };
  const auto Quit = [&] { if (Input.bQuitAsked) Line(TEXT("Close the game?   Enter: yes   Escape: no"), 470, 1.6f, FLinearColor(1.f, 0.8f, 0.3f)); };

  // With the screens of CyberlaneUI on, menu, room, loading, countdown and result are theirs; the stand-in keeps
  // only what no screen has yet: the question before the game closes (Escape at home).
  if (UCyberlaneMatchSubsystem::UsesScreens() && F.screen != Screen::Match && F.screen != Screen::Boot) {
    if (Input.bQuitAsked) {
      Veil(0.75f);
      Quit();
    }
    return;
  }
  switch (F.screen) {
    case Screen::Boot:
      Veil(1.f);
      Line(TEXT("CYBERLANE"), 300, 4.f);
      break;
    case Screen::Home:
    case Screen::Room:
      Veil(1.f);
      Line(TEXT("CYBERLANE"), 220, 4.f);
      Line(TEXT("Enter: a match against bots"), 360);
      Line(TEXT("Escape: close the game"), 400, 1.2f, FLinearColor(0.7f, 0.7f, 0.75f));
      Line(TEXT("(stand-in for the home screen)"), 650, 1.f, FLinearColor(0.45f, 0.45f, 0.5f));
      Quit();
      break;
    case Screen::Loading: {
      Veil(Match->IsWorldBuilt() ? 0.82f : 1.f);
      Line(FString::Printf(TEXT("%s   %s"), *Wide(F.loading.mapName).ToUpper(), *Wide(F.loading.mode)), 150, 3.f);
      float Y = 260;
      for (const LoadingSeat& Seat : F.loading.seats) {
        const FLinearColor Colour = Seat.own ? FLinearColor(0.25f, 1.f, 0.91f) : Seat.team == Team::A ? FLinearColor(1.f, 0.31f, 0.6f) : FLinearColor(0.85f, 0.96f, 0.23f);
        Line(FString::Printf(TEXT("%-8s %3d %%   %s"), *Wide(Seat.figure).ToUpper(), FMath::RoundToInt(Seat.progress * 100), *Wide(Seat.label)), Y, 1.3f, Colour);
        Y += 30;
      }
      if (F.loading.phase == LoadingPhase::Countdown)
        Line(FString::Printf(TEXT("%d"), FMath::Max(1, FMath::CeilToInt32(F.loading.countdownEndsAt - F.now))), Y + 40, 5.f);
      else
        Line(Wide(F.loading.status), Y + 40, 1.4f, FLinearColor(0.7f, 0.7f, 0.75f));
      Line(TEXT("(stand-in for the loading screen)"), 650, 1.f, FLinearColor(0.45f, 0.45f, 0.5f));
      break;
    }
    case Screen::Match: {
      const int32 Seconds = static_cast<int32>(F.now);
      FString State = FString::Printf(TEXT("%d:%02d   camera %s"), Seconds / 60, Seconds % 60, Match->CameraModeName());
      if (Input.AimingSlot >= 0) State += FString::Printf(TEXT("   aiming slot %d"), Input.AimingSlot + 1);
      if (Input.bAttackMoveArmed) State += TEXT("   attack-move");
      if (Input.Hovered.Id != kNoEntity) State += FString::Printf(TEXT("   over %d"), Input.Hovered.Id);
      // With the screens of CyberlaneUI on, nothing of the stand-in lies over them (the menu below stays until theirs opens by Escape).
      if (!UCyberlaneMatchSubsystem::UsesScreens()) {
        DrawText(State, FLinearColor(0.8f, 0.85f, 0.9f), 16 * S, 12 * S, Font, 1.1f * S);
        DrawMatchStandIn(F, *Match, W, H, S);
        if (F.shop.open) DrawShopStandIn(F, Input, W, H, S);
      }
      if (Input.bMenuOpen) {
        Veil(0.7f);
        Line(TEXT("MENU"), 240, 3.f);
        Line(TEXT("Escape: back to the match"), 340);
        Line(TEXT("L: leave the match"), 380);
        Line(TEXT("Q: close the game"), 420);
        Quit();
      }
      break;
    }
    case Screen::Result:
      Veil(0.7f);
      Line(Wide(F.result.title).ToUpper(), 260, 4.f);
      Line(Wide(F.result.winnerLine), 350, 1.4f);
      Line(TEXT("Enter: back to the menu"), 420);
      break;
  }
}

// ---- The match's stand-in interface: what a player must see until the HUD of UI.md is written. Plain rectangles
// and the engine's font, all from the view: bars over what the client gives a bar, the hits' numbers, the own
// Operative's integrity, energy and bandwidth, and the Program slots with key, charge and lock.
namespace {
FLinearColor RelationColour(Relation R) {
  switch (R) {
    case Relation::Self: return FLinearColor(0.25f, 1.f, 0.91f);
    case Relation::Ally: return FLinearColor(0.35f, 0.75f, 1.f);
    case Relation::Enemy: return FLinearColor(1.f, 0.25f, 0.3f);
    default: return FLinearColor(0.9f, 0.85f, 0.6f);
  }
}
}  // namespace

void ACyberlaneStandInHUD::DrawMatchStandIn(const Frame& F, UCyberlaneMatchSubsystem& Match, float W, float H, float S) {
  UFont* Font = GEngine->GetLargeFont();
  // Where a map point at a height is on the canvas, by the view that is drawn.
  const auto OnScreen = [this](float X, float Height, float Y, FVector2D& Out) {
    const FVector P = Canvas->Project(CyberlaneCoords::MapToWorld(X, Y, Height));
    Out = FVector2D(P.X, P.Y);
    return P.Z > 0.0 && P.X > -200.0 && P.Y > -200.0 && P.X < Canvas->ClipX + 200.0 && P.Y < Canvas->ClipY + 200.0;
  };
  const auto Wide = [](Text Value) { return FString(UTF8_TO_TCHAR(std::string(Value).c_str())); };
  const FLinearColor Back(0.f, 0.f, 0.f, 0.7f);
  const auto Centred = [&](const FString& Text, float X, float Y, float Scale, FLinearColor Colour) {
    float Tw = 0, Th = 0;
    GetTextSize(Text, Tw, Th, Font, Scale * S);
    DrawText(Text, Colour, X - Tw / 2, Y, Font, Scale * S);
  };

  // Bars over units and structures.
  const auto DrawBar = [&](const Bar& B, const Vec2& At, Relation R, bool bWide) {
    if (!B.shown || B.maxIntegrity <= 0.f) return;
    FVector2D P;
    // A bar the view gives no height stands over its kind's usual body.
    const float Up = B.above > 0.5f ? B.above : bWide ? 6.5f : B.label.empty() ? 1.6f : 2.5f;
    if (!OnScreen(At.x, Up, At.y, P)) return;
    const float Bw = (bWide ? 96.f : B.label.empty() ? 44.f : 78.f) * S, Bh = (B.label.empty() ? 5.f : 8.f) * S;
    const float X = P.X - Bw / 2, Y = P.Y - Bh;
    DrawRect(Back, X - S, Y - S, Bw + 2 * S, Bh + 2 * S);
    const float Share = FMath::Clamp(B.integrity / B.maxIntegrity, 0.f, 1.f);
    const float Lost = FMath::Clamp(B.recentLoss / B.maxIntegrity, 0.f, 1.f - Share);
    FLinearColor Colour = RelationColour(R);
    if (B.dimmed) Colour.A = 0.45f;
    DrawRect(Colour, X, Y, Bw * Share, Bh);
    if (Lost > 0.f) DrawRect(FLinearColor::White, X + Bw * Share, Y, Bw * Lost, Bh);
    if (!B.label.empty()) Centred(Wide(B.label), P.X, Y - 21 * S, 0.9f, FLinearColor(0.92f, 0.94f, 0.97f));
  };
  for (const Structure& St : F.structures) DrawBar(St.bar, St.pos, St.relation, true);
  for (const Entity& E : F.entities) DrawBar(E.bar, E.pos, E.relation, false);

  // What flies and what lies on the ground, until the effects draw them: a shot is a bright dot with a tail against
  // its way, a zone a ring on the road, the own aim a line (and the circle it would hit).
  const auto Ring = [&](const Vec2& At, float Radius, FLinearColor Colour, float Thick) {
    FVector2D Last;
    bool bLast = false;
    for (int32 I = 0; I <= 40; ++I) {
      const float A = I * (2.f * PI / 40.f);
      FVector2D P;
      const bool bHere = OnScreen(At.x + FMath::Cos(A) * Radius, 0.1f, At.y + FMath::Sin(A) * Radius, P);
      if (bHere && bLast) Canvas->K2_DrawLine(Last, P, Thick * S, Colour);
      Last = P;
      bLast = bHere;
    }
  };
  for (const Zone& Z : F.zones) {
    FLinearColor Colour = RelationColour(Z.relation);
    Colour.A = Z.endsAt > 0 ? 0.9f : 0.55f;
    Ring(Z.pos, Z.radius, Colour, 1.6f);
  }
  for (const Entity& E : F.entities) {
    if (E.kind != EntityKind::Projectile) continue;
    FVector2D P, Tail;
    if (!OnScreen(E.pos.x, 1.2f, E.pos.y, P)) continue;
    const FLinearColor Colour = RelationColour(E.relation);
    if (OnScreen(E.pos.x - E.facing.x * 0.9f, 1.2f, E.pos.y - E.facing.y * 0.9f, Tail)) Canvas->K2_DrawLine(Tail, P, 2.5f * S, Colour);
    DrawRect(FLinearColor::White, P.X - 2.5f * S, P.Y - 2.5f * S, 5 * S, 5 * S);
  }
  if (F.self.aim.shown) {
    const AimIndicator& Aim = F.self.aim;
    FVector2D A, B;
    const FLinearColor Colour = Aim.valid ? FLinearColor(0.25f, 1.f, 0.91f, 0.9f) : FLinearColor(1.f, 0.4f, 0.35f, 0.9f);
    if (OnScreen(Aim.from.x, 0.1f, Aim.from.y, A) && OnScreen(Aim.to.x, 0.1f, Aim.to.y, B)) Canvas->K2_DrawLine(A, B, 2.f * S, Colour);
    if (Aim.radius > 0.f) Ring(Aim.to, Aim.radius, Colour, 2.f);
    if (Aim.range > 0.f) Ring(Aim.from, Aim.range, FLinearColor(Colour.R, Colour.G, Colour.B, 0.35f), 1.2f);
  }

  // The numbers of hits and heals, where the view puts them.
  for (const CombatNumber& N : F.hud.numbers) {
    FVector2D P;
    if (!OnScreen(N.pos.x, N.height, N.pos.y, P)) continue;
    const float Side = (N.slot % 2 == 0 ? -1.f : 1.f) * (10.f + 8.f * (N.slot / 2)) * S;
    Centred(Wide(N.text), P.X + Side, P.Y - 22 * S, N.heavy ? 1.7f : 1.2f, N.taken ? FLinearColor(1.f, 0.35f, 0.35f) : FLinearColor(1.f, 0.93f, 0.6f));
  }

  // The own Operative: integrity, energy, bandwidth, Credits; then the Program slots.
  const Self& Me = F.self;
  const float PanelW = 560 * S, X0 = (W - PanelW) / 2, Y0 = H - 128 * S;
  DrawRect(FLinearColor(0.02f, 0.03f, 0.05f, 0.82f), X0 - 10 * S, Y0 - 10 * S, PanelW + 20 * S, 122 * S);
  const auto MeterRow = [&](const Meter& M, float Y, float Height, FLinearColor Colour, const TCHAR* Name) {
    DrawRect(FLinearColor(0.1f, 0.11f, 0.14f, 1.f), X0, Y, PanelW, Height);
    if (M.max > 0.f) DrawRect(Colour, X0, Y, PanelW * FMath::Clamp(M.value / M.max, 0.f, 1.f), Height);
    Centred(FString::Printf(TEXT("%s %d / %d"), Name, FMath::RoundToInt(M.value), FMath::RoundToInt(M.max)), X0 + PanelW / 2, Y + (Height - 15 * S) / 2, 0.95f, FLinearColor::White);
  };
  MeterRow(Me.integrity, Y0, 20 * S, FLinearColor(0.16f, 0.72f, 0.36f), TEXT("Integrity"));
  MeterRow(Me.energy, Y0 + 23 * S, 14 * S, FLinearColor(0.2f, 0.5f, 0.95f), TEXT("Energy"));
  MeterRow(Me.bandwidth, Y0 + 40 * S, 14 * S, FLinearColor(0.7f, 0.4f, 0.95f), TEXT("Bandwidth"));
  DrawText(FString::Printf(TEXT("%d Credits"), FMath::RoundToInt(Me.credits)), FLinearColor(1.f, 0.85f, 0.35f), X0 + PanelW + 18 * S, Y0, Font, 1.1f * S);
  if (!Me.alive) {
    const int32 Left = FMath::Max(0, FMath::CeilToInt32(Me.respawnAt - F.now));
    Centred(FString::Printf(TEXT("Down. Back in %d s"), Left), W / 2, H * 0.3f, 2.4f, FLinearColor(1.f, 0.5f, 0.5f));
  }
  // Only what the build can hold a Program in: a slot with a key or a Program.
  TArray<const ProgramSlot*> Slots;
  for (const ProgramSlot& P : Me.programs)
    if (!P.key.empty() || !P.id.empty() || P.uplink) Slots.Add(&P);
  const int32 Count = Slots.Num();
  if (Count > 0) {
    const float Gap = 6 * S, Sw = FMath::Min(72 * S, (PanelW - Gap * (Count - 1)) / Count), Sy = Y0 + 58 * S, Sh = 50 * S;
    const float Start = X0 + (PanelW - (Sw * Count + Gap * (Count - 1))) / 2;
    for (int32 I = 0; I < Count; ++I) {
      const ProgramSlot& P = *Slots[I];
      const float X = Start + I * (Sw + Gap);
      const bool bEmpty = P.id.empty() && !P.uplink;
      const bool bLocked = P.lock != SlotLock::None || !P.ready;
      const bool bCast = P.castAt > 0 && F.now - P.castAt < 0.26;
      DrawRect(bCast ? FLinearColor(0.9f, 0.95f, 1.f, 0.9f) : bEmpty ? FLinearColor(0.07f, 0.08f, 0.1f, 0.9f) : bLocked ? FLinearColor(0.16f, 0.17f, 0.2f, 0.95f) : FLinearColor(0.1f, 0.32f, 0.36f, 0.95f), X, Sy, Sw, Sh);
      // The charge that is coming fills the slot from below.
      if (!bEmpty && P.chargeReadyAt > 0 && P.fill > 0.f && P.fill < 1.f) DrawRect(FLinearColor(0.25f, 1.f, 0.91f, 0.28f), X, Sy + Sh * (1.f - P.fill), Sw, Sh * P.fill);
      DrawText(Wide(P.key), FLinearColor(1.f, 1.f, 1.f, bEmpty ? 0.4f : 1.f), X + 3 * S, Sy + 1 * S, Font, 0.9f * S);
      if (bEmpty) continue;
      const FString Name = P.uplink ? FString(TEXT("Uplink")) : Wide(P.name);
      Centred(Name.Left(9), X + Sw / 2, Sy + 16 * S, 0.75f, FLinearColor(0.9f, 0.93f, 0.96f));
      if (!P.chargeTime.empty()) Centred(Wide(P.chargeTime), X + Sw / 2, Sy + 30 * S, 1.2f, FLinearColor(1.f, 0.85f, 0.4f));
      else if (P.maxCharges > 1) Centred(FString::Printf(TEXT("x%d"), P.charges), X + Sw / 2, Sy + 31 * S, 0.9f, FLinearColor(0.7f, 1.f, 0.9f));
      if (P.on) DrawRect(FLinearColor(0.25f, 1.f, 0.91f), X, Sy + Sh - 3 * S, Sw, 3 * S);
      if (P.queued) DrawRect(FLinearColor(1.f, 0.85f, 0.4f), X, Sy, Sw, 2 * S);
    }
  }
}

// ---- The shop's stand-in: the view's rows as lines of text, the cursor on one of those one can act on.
void ACyberlaneStandInHUD::DrawShopStandIn(const Frame& F, const FCyberlaneMatchInput& Input, float W, float H, float S) {
  UFont* Font = GEngine->GetLargeFont();
  const auto Wide = [](Text Value) { return FString(UTF8_TO_TCHAR(std::string(Value).c_str())); };
  DrawRect(FLinearColor(0.01f, 0.012f, 0.02f, 0.88f), 0, 0, W, H);
  TArray<const ShopRow*> Rows;
  FCyberlaneMatchInput::ShopRows(F, Rows);
  const int32 Cursor = FMath::Clamp(Input.ShopCursor, 0, FMath::Max(0, Rows.Num() - 1));
  const float X0 = W * 0.5f - 430 * S;
  float Y = 40 * S;
  DrawText(FString::Printf(TEXT("SHOP    %s Credits"), *Wide(F.shop.hero.credits)), FLinearColor(1.f, 0.85f, 0.35f), X0, Y, Font, 2.f * S);
  Y += 40 * S;
  DrawText(TEXT("Up / Down: row    Right or Enter: buy, open    Left or Backspace: sell, close    P or Escape: back to the match"), FLinearColor(0.7f, 0.72f, 0.78f), X0, Y, Font, 0.95f * S);
  Y += 22 * S;
  if (!F.shop.canShop && !F.shop.access.empty()) {
    DrawText(Wide(F.shop.access), FLinearColor(1.f, 0.5f, 0.45f), X0, Y, Font, 1.1f * S);
    Y += 22 * S;
  }
  if (!F.shop.checkout.message.empty()) {
    DrawText(Wide(F.shop.checkout.message), F.shop.checkout.bad ? FLinearColor(1.f, 0.5f, 0.45f) : FLinearColor(0.6f, 1.f, 0.8f), X0, Y, Font, 1.1f * S);
    Y += 22 * S;
  }
  Y += 8 * S;
  const float RowH = 21 * S;
  const int32 Fits = FMath::Max(5, FMath::FloorToInt((H - Y - 30 * S) / RowH));
  const int32 First = FMath::Clamp(Cursor - Fits / 2, 0, FMath::Max(0, Rows.Num() - Fits));
  for (int32 I = First; I < Rows.Num() && I < First + Fits; ++I) {
    const ShopRow& R = *Rows[I];
    const bool bHere = I == Cursor;
    if (bHere) DrawRect(FLinearColor(0.1f, 0.32f, 0.36f, 0.9f), X0 - 8 * S, Y - 1 * S, 876 * S, RowH);
    const float Indent = R.depth * 22 * S;
    FString Name = Wide(R.name);
    if (R.expandable) Name = (R.expanded ? TEXT("v ") : TEXT("> ")) + Name;
    if (!R.hotkey.empty()) Name = TEXT("[") + Wide(R.hotkey) + TEXT("] ") + Name;
    const bool bCan = (R.up.exists && R.up.lock.empty()) || R.expandable || R.down.exists;
    DrawText(Name.Left(46), bCan ? FLinearColor::White : FLinearColor(0.55f, 0.57f, 0.62f), X0 + Indent, Y, Font, 1.f * S);
    FString Value = Wide(R.level);
    if (!R.now.empty()) Value += TEXT("  ") + Wide(R.now);
    if (!R.next.empty()) Value += TEXT(" -> ") + Wide(R.next);
    DrawText(Value.Left(34), FLinearColor(0.75f, 0.9f, 1.f), X0 + 420 * S, Y, Font, 0.95f * S);
    DrawText(Wide(R.price), R.priceDimmed ? FLinearColor(0.6f, 0.55f, 0.4f) : FLinearColor(1.f, 0.85f, 0.35f), X0 + 690 * S, Y, Font, 1.f * S);
    if (bHere && R.up.exists && !R.up.lock.empty()) DrawText(Wide(R.up.lock), FLinearColor(1.f, 0.5f, 0.45f), X0 + 760 * S, Y, Font, 0.9f * S);
    Y += RowH;
    if (bHere && !R.sub.empty()) {
      DrawText(Wide(R.sub).Left(110), FLinearColor(0.7f, 0.72f, 0.78f), X0 + Indent + 18 * S, Y, Font, 0.85f * S);
      Y += RowH * 0.9f;
    }
  }
  if (!Rows.Num()) DrawText(TEXT("The shop lists nothing to buy."), FLinearColor(0.7f, 0.72f, 0.78f), X0, Y, Font, 1.2f * S);
}
