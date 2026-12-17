// HALO's per-figure mic memory, harmonic swing ribbon and coiled wrist cable.
// Sheet: docs/unreal/modules/fx/halo.md, "HaloMic.cpp". Browser reference: game/haloFx/micFx.ts:1-135.
#include "HaloMic.h"

#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFxRuntime.h"
#include "HaloDraw.h"
#include "Runtime/BeatDispatch.h"
#include "client/view/frame.h"

namespace {
constexpr double Cm = 100.0;
constexpr float CableLength = 1.7f;
constexpr float InFist = 0.25f;
constexpr double RibbonStep = 0.05;
constexpr float RibbonLife = 0.24f;
constexpr double Fresh = 0.25;
constexpr double Never = -TNumericLimits<double>::Max();

struct FMicMemory {
  double SeenAt = Never;
  FVector Standing = FVector::ZeroVector;
  FVector Head = FVector::ZeroVector;
  FVector Laid = FVector::ZeroVector;
  double LaidAt = Never;
  double RibbonUntil = Never;
  float RibbonWidth = 0.3f;
  double PrepAt = Never;
};

TMap<cl::view::EntityId, FMicMemory> Mics;

bool FreshAt(const FMicMemory& Mic, double Now) {
  return Now >= Mic.SeenAt && Now - Mic.SeenAt < Fresh;
}
}  // namespace

void SwingRibbon(cl::view::EntityId Unit, double Now, float Seconds, float Width) {
  FMicMemory& Mic = Mics.FindOrAdd(Unit);
  Mic.RibbonUntil = FMath::Max(Mic.RibbonUntil, Now + Seconds);
  Mic.RibbonWidth = Width;
}

void NotePrep(cl::view::EntityId Unit, double Now) {
  Mics.FindOrAdd(Unit).PrepAt = Now;
}

bool SawPrep(cl::view::EntityId Unit, double Now) {
  const FMicMemory* Mic = Mics.Find(Unit);
  return Mic && Now >= Mic->PrepAt && Now - Mic->PrepAt < 0.4;
}

TOptional<FVector> MicHeadOf(cl::view::EntityId Unit, double Now) {
  const FMicMemory* Mic = Mics.Find(Unit);
  if (Mic && FreshAt(*Mic, Now)) {
    return Mic->Head;
  }
  return {};
}

TOptional<FVector> MicHeadNear(const FVector& Ground, double Now, float Within) {
  double BestDistance = Within * Cm;
  TOptional<FVector> Head;
  for (const auto& Pair : Mics) {
    const FMicMemory& Mic = Pair.Value;
    if (FreshAt(Mic, Now)) {
      const double Distance = FVector::Dist2D(Ground, Mic.Standing);
      if (Distance < BestDistance) {
        BestDistance = Distance;
        Head = Mic.Head;
      }
    }
  }
  return Head;
}

float CableSag(float Apart, float Length) {
  if (Apart >= Length) {
    return 0.f;
  }
  return FMath::Min(0.32f, 0.2f * FMath::Sqrt(Length * Length - Apart * Apart));
}

namespace {
void HaloFigure(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  static const FName HeadSocket(TEXT("socket_hand_r"));
  static const FName GripSocket(TEXT("mic"));
  static const FName WristSocket(TEXT("rightHand"));
  const auto Unit = Beat.Target;
  FVector Head;
  if (!Fx.Socket(Unit, HeadSocket, Head)) {
    return;
  }
  const cl::view::Entity* Figure = CyberlaneFxFrame().find(Unit);
  if (!Figure) {
    return;
  }

  FMicMemory& Mic = Mics.FindOrAdd(Unit);
  const bool bFresh = FreshAt(Mic, Beat.Now);
  Mic.SeenAt = Beat.Now;
  Mic.Standing = CyberlaneCoords::MapToWorld(Figure->pos.x, Figure->pos.y);

  if (Beat.Now < Mic.RibbonUntil && bFresh) {
    if (Beat.Now - Mic.LaidAt > Fresh) {
      Mic.Laid = Mic.Head;
      Mic.LaidAt = Beat.Now;
    } else if (FVector::DistSquared(Head, Mic.Laid) >= FMath::Square(RibbonStep * Cm)) {
      HaloDraw::FWaveOpts Pluck;
      Pluck.Mode = 1;
      Pluck.PerMetre = 2.2f;
      Pluck.Amp = 0.75f;
      Pluck.Hdr = 1.2f;
      Pluck.Overtone = 1;
      HaloDraw::WaveBetween(Fx, RibbonLife, Mic.Laid / Cm, Head / Cm, Mic.RibbonWidth, Beat.Team, Pluck);
      Mic.Laid = Head;
      Mic.LaidAt = Beat.Now;
    }
  }
  Mic.Head = Head;

  FVector Grip, Wrist;
  if (!Fx.Socket(Unit, GripSocket, Grip)) {
    return;
  }
  if (!Fx.Socket(Unit, WristSocket, Wrist)) {
    return;
  }

  // Keep the socket memory in world centimetres. The draw helpers take endpoints in metres.
  Grip /= Cm;
  Wrist /= Cm;
  const float Apart = FVector::Distance(Grip, Wrist);
  if (Apart < 0.06f) {
    return;
  }
  const float Thrown = FMath::Clamp((Apart - InFist) / 0.5f, 0.f, 1.f);
  const float Sag = CableSag(Apart, CableLength) * (0.35f + 0.65f * Thrown);
  FVector Mid = (Grip + Wrist) * 0.5;
  Mid.Z = FMath::Max(0.05, Mid.Z - Sag);
  const float Taut = Apart / CableLength;
  const float Hdr = 0.8f + 0.5f * Thrown;
  const float Thick = 0.15f + 0.85f * FMath::Max(Thrown, Taut);
  HaloDraw::CablePiece(Fx, Wrist, Mid, Beat.Team, 7000 + 2 * Unit, Thick, Hdr);
  HaloDraw::CablePiece(Fx, Mid, Grip, Beat.Team, 7001 + 2 * Unit, Thick, Hdr);
}
}  // namespace

CYBERLANE_REGISTER(Ability, HaloMic) {
  Registry.Add(TEXT("halo.figure"), FCyberlaneAbilityEntry{TEXT("halo"), &HaloFigure});
}
