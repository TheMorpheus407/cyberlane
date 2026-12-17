#include "CameraDriver.h"
#include "CyberlaneCameraRig.h"
#include "Input/MatchInput.h"

using namespace cl::view;

const TCHAR* FCyberlaneCameraDriver::ModeName(EMode Mode) {
  switch (Mode) {
    case EMode::Locked: return TEXT("locked");
    case EMode::Centre: return TEXT("centre held");
    case EMode::Gliding: return TEXT("gliding");
    case EMode::Suspended: return TEXT("suspended");
    default: return TEXT("free");
  }
}

bool FCyberlaneCameraDriver::IsMatchCamera(const Frame& Frame) {
  return Frame.screen == Screen::Loading || Frame.screen == Screen::Match || Frame.screen == Screen::Result;
}

void FCyberlaneCameraDriver::Update(ACyberlaneCameraRig& Rig, const Frame& Frame, FCyberlaneMatchInput& Input, double DeltaSeconds, double ViewportHeight) {
  ClockMs += DeltaSeconds * 1000.0;
  const FCyberlaneBindings& Settings = Input.GetBindings();
  const Entity* Own = Frame.find(Frame.self.entity);
  const bool bAlive = Own && Own->action.kind != ActionKind::Dead;
  const FVector2D OwnAt = Own ? FVector2D(Own->pos.x, Own->pos.y) : FVector2D::ZeroVector;

  // The match starts on the own Operative (its team's spawn of its seat), from its loading on: a loading that begins
  // places the camera anew, also when it follows a result without a menu between them.
  if (Frame.screen == Screen::Loading && Seen != Screen::Loading) bPlaced = false;
  Seen = Frame.screen;
  if (!bPlaced && Own) {
    Rig.JumpTo(OwnAt.X, OwnAt.Y);
    bPlaced = true;
  }

  // Beats of this frame: the glide after a relocation, and what shakes the picture.
  const bool bShake = Settings.Toggle(TEXT("screenShake"), true) && !Settings.Toggle(TEXT("reducedMotion"), false);
  const bool bLocked = Settings.Toggle(TEXT("cameraLocked"), false);
  const auto Towards = [&](Vec2 From, double& Dx, double& Dz) {
    Dx = From.x - OwnAt.X;
    Dz = From.y - OwnAt.Y;
    if (FMath::Abs(Dx) + FMath::Abs(Dz) < 1e-3) { Dx = 1; Dz = 0; }
  };
  for (const Event& E : Frame.events) {
    double Dx = 1, Dz = 0;
    if (const Relocation* Move = std::get_if<Relocation>(&E.beat)) {
      // The focus glides to where the own Operative landed, when the camera was with it.
      if (bLocked || Input.bCentreHeld || FVector2D::Distance(FVector2D(Rig.FocusX, Rig.FocusY), FVector2D(Move->from.x, Move->from.y)) < 12.0)
        Rig.FocusOnRelocation(Move->to.x, Move->to.y);
    } else if (const Damage* Hit = std::get_if<Damage>(&E.beat)) {
      if (!Own) continue;
      if (Hit->attacker == Own->id) {
        Towards(Hit->pos, Dx, Dz);
        if (Hit->sourceKind == SourceKind::BasicAttack) Rig.Kick(ClockMs, Dx, Dz, 2.4, 95, 60);
        else if (Hit->ultimate) Rig.Kick(ClockMs, Dx, Dz, 6.0, 145, 90);
        else Rig.Kick(ClockMs, Dx, Dz, 4.2, 110, 90);
      } else if (Hit->target == Own->id && Own->maxIntegrity > 0.f && Hit->amount >= 0.08f * Own->maxIntegrity) {
        Rig.Kick(ClockMs, 1, 0, 3.0, 95, 160);
      }
    } else if (const CastStart* Cast = std::get_if<CastStart>(&E.beat)) {
      if (Cast->ultimate && Cast->caster == Frame.self.entity && bShake) Rig.UltPulse(ClockMs, 1.8, 6.2);
    } else if (const Death* Fall = std::get_if<Death>(&E.beat)) {
      if (Fall->entity == Frame.self.entity) Rig.Kick(ClockMs, 1, 0, 5.8, 180);
    } else if (const Kill* Taken = std::get_if<Kill>(&E.beat)) {
      if (Taken->killer == Frame.self.seat) Rig.Kick(ClockMs, 1, 0, 5.4, 150);
    } else if (const Uplink* Link = std::get_if<Uplink>(&E.beat)) {
      if (Link->entity == Frame.self.entity && (Link->step == UplinkStep::Depart || Link->step == UplinkStep::Arrive)) Rig.Kick(ClockMs, 1, 0, 3.8, 120);
    }
  }

  for (float Notches = Input.TakeWheel(); FMath::Abs(Notches) >= 0.5f; Notches -= FMath::Sign(Notches)) {
    if (!Input.bSuspended) Rig.Zoom(Notches);
  }

  // Follow while locked or the centre key is held, and only a living Operative; else pan. Suspended: neither.
  const bool bFollow = !Input.bSuspended && (bLocked || Input.bCentreHeld) && bAlive;
  const FVector2D Pan = Input.bSuspended ? FVector2D::ZeroVector : Input.Pan;
  Rig.Update(DeltaSeconds, bFollow ? &OwnAt : nullptr, Pan.X, Pan.Y, Settings.Value(TEXT("panSpeed"), 36.f));
  Rig.DrawImpact(ClockMs, ViewportHeight, bShake);
  Current = Input.bSuspended ? EMode::Suspended : Rig.IsGliding() ? EMode::Gliding : !bFollow ? EMode::Free : bLocked ? EMode::Locked : EMode::Centre;
}
