// MVP's Uplink channel, transitions and respawn, from docs/unreal/modules/fx/mvp.md
// and Fx.md §9. Browser reference: packages/client/src/game/mvpFx/uplinkFx.ts (1-85).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneFxSparks.h"
#include "MvpDraw.h"

namespace {
using namespace CyberlaneMvp;

constexpr float DiscRadius = 1.9f;
constexpr float Hold = 0.1f;
constexpr float Tau = 2.f * UE_PI;

FVector2D GroundMetres(const FCyberlaneFxBeat& Beat) {
  return CyberlaneCoords::WorldToMap(Beat.At);
}

void RimColumn(FCyberlaneFxRuntime& Fx, double Now, const FVector2D& At, float FromHeight, float Speed, const FLinearColor& Team) {
  for (int32 I = 0; I < 3; ++I) {
    const auto EmitRim = [At, FromHeight, Speed, Team, I](FCyberlaneFxRuntime& Runtime) {
      FCyberlaneMvpRingCall Call;
      Call.Style = EMvpRingStyle::Rim;
      Call.Radius = 1.05f - I * 0.22f;
      Call.Radius1 = 0.55f - I * 0.1f;
      Call.Count = 16;
      Call.Rise = Speed * (1.f + I * 0.3f);
      Call.Spin = 5.f;
      Call.Hdr = 1.3f;
      Call.Ease = 2.0f;
      Ring(Runtime, 0.42f, At, FromHeight, Team, Call);
    };
    if (I == 0) EmitRim(Fx);
    else Fx.Schedule(Now + I * 0.05, EmitRim);
  }
}

void Channel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundMetres(Beat);
  const float P = Beat.Progress;
  const float Ant = Beat.Anticipation;
  const float Elapsed = FMath::Max(0.f, Beat.Since);

  FCyberlaneMvpSealCall Disc;
  Disc.Style = EMvpSealStyle::Disc;
  Disc.Size = DiscRadius;
  Disc.Phase = Elapsed * (0.9f + 0.8f * P) + Ant * Ant * 2.5f;
  Disc.bGround = true;
  Disc.Hdr = 0.8f + 0.25f * P + 0.25f * Ant;
  Disc.Tag = Tag(EMvpHeld::UplinkDisc, Beat.Source);
  Seal(Fx, Hold, At, 0.09f, Beat.Team, Disc);

  if (Ant > 0.f) {
    FCyberlaneMvpSealCall Spring;
    Spring.Style = EMvpSealStyle::Spring;
    Spring.Size = DiscRadius * (0.95f - 0.4f * Ant);
    Spring.Count = 5.f;
    Spring.Speed = -16.f;
    Spring.bGround = true;
    Spring.Hdr = 1.0f + 0.5f * Ant;
    Spring.Tag = Tag(EMvpHeld::UplinkSpring, Beat.Source);
    Seal(Fx, Hold, At, 0.1f, Beat.Team, Spring);
  }

  // The key winds an eighth of a turn per click; the clicks come faster as the channel fills.
  const float Clicks = Elapsed * 2.5f + P * P * Elapsed * 3.5f;
  const float Stepped = FMath::FloorToFloat(Clicks) + FMath::Min(1.f, FMath::Frac(Clicks) / 0.3f);
  const FVector2D KeyAt = At + FVector2D(KeySide, 0.0);

  FCyberlaneMvpSealCall Key;
  Key.Style = EMvpSealStyle::Key;
  Key.Size = 0.42f + 0.12f * P;
  Key.Phase = Stepped * Tau / 8.f;
  Key.Tilt = HeldUp;
  Key.Hdr = 1.2f + 0.4f * Ant;
  Key.Tag = Tag(EMvpHeld::UplinkKey, Beat.Source);
  Seal(Fx, Hold, KeyAt, KeyHeight, Beat.Team, Key);

  FCyberlaneMvpGearCall Pins;
  Pins.Style = EMvpGearStyle::Pins;
  Pins.Size = 0.66f + 0.1f * P;
  Pins.Teeth = 12;
  Pins.Phase = Tau * P * 11.f / 12.f;
  Pins.Tilt = Face;
  Pins.Hdr = 0.9f + 0.4f * P;
  Pins.Tag = Tag(EMvpHeld::UplinkPins, Beat.Source);
  Gear(Fx, Hold, KeyAt, KeyHeight - 0.02f, Beat.Team, Pins);

  Fx.LightHold(Tag(EMvpHeld::UplinkDisc, Beat.Source), CyberlaneCoords::MapToWorld(At.X, At.Y, 1.3), Brass, 2.6f * Cm, 0.5f + 0.7f * P + 0.6f * Ant, Hold, 2);

  if (!Beat.bMote) return;
  FRandomStream& Random = Fx.Random();
  const float Angle = Random.FRandRange(0.f, Tau);
  const float Radius = DiscRadius * (0.45f + 0.5f * Random.FRand());
  FCyberlaneSparkSpec Note;
  Note.Kind = ECyberlaneSpark::Ember;
  Note.Origin = CyberlaneCoords::MapToWorld(At.X + FMath::Sin(Angle) * Radius, At.Y + FMath::Cos(Angle) * Radius, 0.15);
  Note.Velocity = FVector(0.0, 0.0, (1.6 + 1.2 * Random.FRand()) * Cm);
  Note.Colour = Random.FRand() < 0.3f ? Beat.Team : Ivory;
  Note.Size = 0.1f * Cm;
  Note.Life = 0.9f;
  Note.Hdr = 1.7f;
  Note.Gravity = -0.4f * Cm;
  Note.Drag = 0.6f;
  Fx.Sparks().Emit(Note);
}

void Depart(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundMetres(Beat);
  RimColumn(Fx, Beat.Now, At, 0.3f, 9.f, Beat.Team);

  FCyberlaneMvpSealCall Spring;
  Spring.Style = EMvpSealStyle::Spring;
  Spring.Size = 0.9f;
  Spring.Size1 = DiscRadius * 1.15f;
  Spring.Count = 4.f;
  Spring.Speed = 12.f;
  Spring.bGround = true;
  Spring.Hdr = 1.3f;
  Spring.Ease = 3.4f;
  Seal(Fx, 0.5f, At, 0.09f, Beat.Team, Spring);

  Fx.StarFlare(CyberlaneCoords::MapToWorld(At.X, At.Y, 1.25), Ivory, 1.5f * Cm, 0.14f, 2.4f);
  CogChips(Fx, At, 1.0f, FVector2D(0.0, 1.0), 10, 4.f, Beat.Team);
  Fx.Embers(CyberlaneCoords::MapToWorld(At.X, At.Y, 0.0), DiscRadius * 0.7f * Cm, Brass, Beat.Team, Fx.ScaledCount(8), 1.0f, 0.2f * Cm);
  Fx.LightBurst(Beat.Now, CyberlaneCoords::MapToWorld(At.X, At.Y, 1.4), Brass, 3.6f * Cm, 2.2f, 0.4f, 0.015f, 4);
}

void Arrive(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundMetres(Beat);
  const FLinearColor Team = Beat.Team;
  RimColumn(Fx, Beat.Now, At, 4.2f, -8.5f, Team);

  Fx.Schedule(Beat.Now + 0.16, [At, Team](FCyberlaneFxRuntime& Runtime) {
    FCyberlaneMvpSealCall Spring;
    Spring.Style = EMvpSealStyle::Spring;
    Spring.Size = 0.7f;
    Spring.Size1 = DiscRadius;
    Spring.Count = 4.f;
    Spring.Speed = 8.f;
    Spring.bGround = true;
    Spring.Hdr = 1.25f;
    Spring.Ease = 3.2f;
    Seal(Runtime, 0.7f, At, 0.09f, Team, Spring);

    FCyberlaneMvpSealCall Key;
    Key.Style = EMvpSealStyle::Key;
    Key.Size = 0.6f;
    Key.Size1 = 0.48f;
    Key.Speed = 10.f;
    Key.Tilt = HeldUp;
    Key.Hdr = 1.3f;
    Seal(Runtime, 0.6f, At + FVector2D(KeySide, 0.0), KeyHeight, Team, Key);

    FCyberlaneMvpRingCall Chime;
    Chime.Style = EMvpRingStyle::Chime;
    Chime.Radius = 0.8f;
    Chime.Radius1 = DiscRadius * 1.1f;
    Chime.Count = 12;
    Chime.Hdr = 1.15f;
    Chime.Ease = 3.0f;
    Ring(Runtime, 0.5f, At, 0.11f, Team, Chime);

    Runtime.StarFlare(CyberlaneCoords::MapToWorld(At.X, At.Y, 1.2), Ivory, 1.2f * Cm, 0.13f, 2.2f);
    Runtime.Embers(CyberlaneCoords::MapToWorld(At.X, At.Y, 0.0), DiscRadius * 0.8f * Cm, Brass, Team, Runtime.ScaledCount(8), 1.0f, 0.2f * Cm);
    Runtime.LightBurst(Runtime.Clock(), CyberlaneCoords::MapToWorld(At.X, At.Y, 1.2), Brass, 3.4f * Cm, 2.0f, 0.45f, 0.015f, 4);
  });
}

void BreakChannel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundMetres(Beat);
  FCyberlaneMvpSealCall Cracks;
  Cracks.Style = EMvpSealStyle::Cracks;
  Cracks.Size = DiscRadius;
  Cracks.Phase = static_cast<float>(FMath::Fmod(Beat.Now * 7.0, 5.0));
  Cracks.bGround = true;
  Cracks.Hdr = 1.4f;
  Seal(Fx, 0.6f, At, 0.095f, Beat.Team, Cracks);
  CogChips(Fx, At, 1.6f, FVector2D(0.0, 1.0), 12, 3.5f, Kintsugi);
  Fx.LightBurst(Beat.Now, CyberlaneCoords::MapToWorld(At.X, At.Y, 1.0), Kintsugi, 2.4f * Cm, 1.2f, 0.34f, 0.015f, 2);
}
}  // namespace

CYBERLANE_REGISTER(Ability, MvpUplink) {
  static const FName Kit(TEXT("mvp"));
  Registry.Add(TEXT("mvp.uplinkChannel"), FCyberlaneAbilityEntry{Kit, &Channel});
  // Fx.md §9: the first channel frame supplies the start picture.
  Registry.Add(TEXT("mvp.uplinkStart"), FCyberlaneAbilityEntry{Kit, [](FCyberlaneFxRuntime&, const FCyberlaneFxBeat&) {}});
  Registry.Add(TEXT("mvp.uplinkDepart"), FCyberlaneAbilityEntry{Kit, &Depart});
  Registry.Add(TEXT("mvp.uplinkArrive"), FCyberlaneAbilityEntry{Kit, &Arrive});
  Registry.Add(TEXT("mvp.respawn"), FCyberlaneAbilityEntry{Kit, &Arrive});
  Registry.Add(TEXT("mvp.uplinkBreak"), FCyberlaneAbilityEntry{Kit, &BreakChannel});
}
