// LUX's line Program: the beam from her side-profile pose. Wind-up: three rings stand along the aim and draw tight
// like a lens finding focus, a hairline runs from the Applicator through them. Release: the rings fly open, PIP
// clicks. Flight: the beam grows with the server's shot, a ring rides its head; when the shot is gone the beam
// collapses onto its core.
// docs/unreal/modules/fx/lux.md, "LuxLine.cpp". Browser reference: luxFx/lineBeamFx.ts:1-122,
// luxFx/luxFxManager.ts:260-274, 367-371.
// Fixed: three focus rings at 0.9, 1.8, 2.7 m with their sizes, the lock hairline, the beam from the first-seen point
// to the shot with half width 0.3, the collapse over 0.3 s, kick and push.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Lux/LuxDraw.h"

namespace LuxLine {
using namespace LuxDraw;

const FName Applicator(TEXT("applicator"));
// Distances of the focus rings from the Applicator's tip, metres.
constexpr double FocusRings[] = {0.9, 1.8, 2.7};
// Height a Program shot settles at after it leaves the muzzle, metres.
constexpr double ShotHeight = 1.12;
// The kit's own pace of a shot's glitter (the beat's bShed is the dispatch's 0.03 s).
constexpr double ShedEvery = 0.035;
// Tags of a shot's held pieces: the sheet's 5000 + k and 6000 + k with k = id mod 900.
constexpr int32 BeamTag = 5000, HeadTag = 6000;

struct FLine {
  FCyberlaneLuxAim Aim;
  FVector Along;
  FVector Muzzle;  // the Applicator's tip now
  double MuzzleHeight;

  FLine(const FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) : Aim(CyberlaneLuxAimOf(Beat.Dir)), Along(Flat(Aim.U)) {
    CyberlaneLuxSocketPoint(Fx, Beat.Source, Applicator, Beat.Origin, Muzzle);
    MuzzleHeight = Metres(Muzzle.Z);
  }
  // Where the shot's line is `Distance` metres from the tip: it leaves at the tip's height and settles within three metres.
  FVector On(double Distance) const {
    return AtHeight(Muzzle + Along * Cm(Distance), MuzzleHeight + (ShotHeight - MuzzleHeight) * FMath::Min(1.0, Distance / 3.0));
  }
};

void Anticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, false)) return;
  const FLine Line(Fx, Beat);
  const float W = Beat.Windup;
  const double Reach = FMath::Max(4.0, Metres(Beat.Length));

  // Three rings draw tight like a lens finding focus.
  for (int32 I = 0; I < 3; ++I) {
    FCyberlaneFxMesh Ring = Card(Glyph::Ring, Beat.Team, W - I * W / 5.f + 0.04f, Line.On(FocusRings[I]), 0.62 - 0.06 * I, 0.3 - 0.03 * I);
    Ring.Delay = I * W / 5.0;
    Ring.Intensity = 1.4f;
    Ring.P1 = 1.f;
    Ring.Extra.Y = 1.3f;
    Ring.Ease = 2.f;
    Fx.Emit(Ring);
  }
  // The hairline from the tip through the rings.
  FCyberlaneFxMesh Lock = Piece(Pool::Beams, Beat.Team, W + 0.03f, FVector::ZeroVector, Size(0.05, 0.05, 1.0));
  CyberlaneLuxOnSocket(Fx, Lock, Beat.Source, Applicator, Beat.Origin);
  Lock.Aim = AtHeight(Line.Muzzle + Line.Along * Cm(Reach), ShotHeight);
  Lock.Mode = Beam::Lock;
  Lock.Intensity = 1.2f;
  Lock.Extra.X = static_cast<float>(Reach);
  Fx.Emit(Lock);

  CyberlaneLuxStartTrail(Fx, Beat.Source, Applicator, Trail(Ribbon::Gloss, 0.07, W, 0.25f, 0.35f, Beat.Team, 1.2f));
  Fx.StarFlare(Line.Muzzle, Pearl(), static_cast<float>(Cm(0.4)), W + 0.05f, 2.0f);
  CyberlaneLuxPipShutterAhead(Fx, Beat.Now, Beat.Source, Beat.Origin, Beat.Team, W);
  Fx.LightBurst(Beat.Now, Line.Muzzle, Pearl(), static_cast<float>(Cm(2.0)), 0.6f, W + 0.1f, W * 0.8f, 3);
}

void Release(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, true)) return;
  const FLine Line(Fx, Beat);
  Shove(Fx, Beat.Source, Beat.Now, -Line.Aim.U, {.Slide = 0.14, .Tilt = 0.1f, .Life = 0.26f, .Attack = 0.25f});
  Fx.Kick(Beat.Source, Line.Aim.U, 4.2f, 110.f);

  // The shot passes each ring a moment later than the last; each flies open as it does.
  for (int32 I = 0; I < 3; ++I) {
    FCyberlaneFxMesh Ring = Card(Glyph::Ring, Beat.Team, 0.3f, Line.On(FocusRings[I]), 0.3 - 0.03 * I, 0.95 - 0.12 * I);
    Ring.Delay = I * 0.02;
    Ring.Intensity = 1.6f;
    Ring.Extra.Y = 1.2f;
    Ring.Ease = 3.2f;
    Fx.Emit(Ring);
  }
  CyberlaneLuxSparkle(Fx, Line.Muzzle, 0.9f);
  CyberlaneLuxPipFlash(Fx, Beat.Now, Beat.Source, Beat.Origin, Beat.Team, true);
  CyberlaneLuxGlitter(Fx, Line.Muzzle, FVector(Line.Aim.U.X, Line.Aim.U.Y, 0.2), 10, 9.f, 0.45f);
  Fx.LightBurst(Beat.Now, Line.Muzzle + Line.Along * Cm(1.2), Pearl(), static_cast<float>(Cm(2.6)), 1.1f, 0.28f, 0.015f, 4);
}

FCyberlaneFxMesh BeamOf(const FShotMemory& Shot, float Life, float Look) {
  FCyberlaneFxMesh Ray = Piece(Pool::Beams, Shot.Team, Life, Shot.Start, Size(0.3, 0.3, 1.0));
  Ray.Aim = Shot.Last;
  Ray.Mode = Look;
  Ray.Intensity = 1.3f;
  Ray.Extra.X = static_cast<float>(Metres(FVector::Dist2D(Shot.Start, Shot.Last)));
  return Ray;
}

// One frame of the shot in flight: the beam from where it was first seen to where it is, a ring on its head.
void Projectile(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  TMap<int32, FShotMemory>& Shots = Memory(Fx).Shots;
  FShotMemory* Shot = Shots.Find(Beat.Id);
  if (!Shot) {
    Shot = &Shots.Add(Beat.Id);
    Shot->Start = Beat.At;
  }
  Shot->Last = Beat.At;
  Shot->Team = Beat.Team;
  Shot->Seen = Beat.Now;
  const bool bShed = Beat.Now - Shot->Shed >= ShedEvery;
  if (bShed) Shot->Shed = Beat.Now;
  const int32 K = Beat.Id % 900;

  if (FVector::Dist2D(Shot->Start, Shot->Last) > Cm(0.3)) {
    FCyberlaneFxMesh Ray = BeamOf(*Shot, 0.1f, Beam::Growing);
    Ray.Tag = BeamTag + K;
    Fx.Emit(Ray);
  }
  FCyberlaneFxMesh Head = Card(Glyph::Ring, Beat.Team, 0.08f, Beat.At, 0.36, 0.36);
  Head.Intensity = 1.7f;
  Head.P1 = 1.f;
  Head.Extra.Y = 1.5f;
  Head.Tag = HeadTag + K;
  Fx.Emit(Head);
  Fx.LightHold(BeamTag + K, Beat.At, Pearl(), static_cast<float>(Cm(2.2)), 0.8f, 0.09f, 3);
  if (bShed) {
    const FVector2D U = CyberlaneLuxAimOf(Beat.Dir).U;
    CyberlaneLuxGlitter(Fx, Beat.At, FVector(-U.X, -U.Y, 0.1), 2, 2.5f, 0.5f);
  }
}

// The shot is gone (it hit, or ran out): what it drew collapses onto its core and leaves. The dispatch raises
// `shotEnd` for every shot that has not been seen for 0.06 s; only a Program shot of hers has an account here.
void ShotEnd(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  TMap<int32, FShotMemory>& Shots = Memory(Fx).Shots;
  const FShotMemory* Shot = Shots.Find(Beat.Id);
  if (!Shot) return;
  if (FVector::Dist2D(Shot->Start, Shot->Last) >= Cm(0.6)) Fx.Emit(BeamOf(*Shot, 0.3f, Beam::Fading));
  Shots.Remove(Beat.Id);
}
}  // namespace LuxLine

CYBERLANE_REGISTER(Ability, LuxLine) {
  Registry.Add(TEXT("lux.castLineAnticipation"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxLine::Anticipation});
  Registry.Add(TEXT("lux.castLineRelease"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxLine::Release});
  Registry.Add(TEXT("lux.projectile"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxLine::Projectile});
  Registry.Add(TEXT("lux.shotEnd"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxLine::ShotEnd});
}
