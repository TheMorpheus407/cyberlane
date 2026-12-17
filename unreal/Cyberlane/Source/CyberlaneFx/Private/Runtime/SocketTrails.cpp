// Strips that follow a socket of a drawn figure: 14 trails, each the path its socket travelled over the last
// moments, drawn as one strip that faces the camera, with the material of a pool (FCyberlaneFxRuntime::Strip draws
// it: Runtime/Strips.cpp). docs/unreal/modules/fx/shared.md, "SocketTrails.cpp"; Fx.md, section 5.
// Browser reference: luxFx/socketTrail.ts:11-166, luxFx/trailPath.ts:17-146.
#include "CyberlaneFxRuntime.h"
#include "Runtime/DrawOrder.h"
#include "Runtime/FrameRead.h"
#include "Runtime/MeshPools.h"
#include "Runtime/Strips.h"

namespace CyberlaneFxSocketTrails {
constexpr int32 TrailCount = 14;
constexpr int32 MostSamples = 40;
static_assert(MostSamples <= CyberlaneFxStrips::MostPoints);
// A position nearer than this to the newest sample replaces it instead of being appended.
constexpr double LeastStepMetres = 0.03;
constexpr double ShortestFade = 0.02;

/** One trail: what was asked for and the path so far (oldest first), positions and their times side by side. */
struct FTrail {
  FCyberlaneFxTrail Spec;
  cl::view::EntityId Unit = cl::view::kNoEntity;
  FName Socket;
  int32 Tag = 0;     // the kit's own (FCyberlaneFxRuntime::KitTag)
  int32 Handle = 0;  // what TrailStart returned for it last
  double SamplingEnds = 0.0;
  bool bSamplesForEver = false;
  bool bRunning = false;
  TArray<FVector, TInlineAllocator<MostSamples>> Path;
  TArray<double, TInlineAllocator<MostSamples>> Times;

  bool Samples(double Now) const { return bSamplesForEver || Now <= SamplingEnds; }
  // For "whose sampling ends first": one that never ends by itself ends last.
  double EndsForChoice() const { return bSamplesForEver ? TNumericLimits<double>::Max() : SamplingEnds; }

  void Add(const FVector& At, double Now) {
    if (Path.Num() > 1 && FVector::DistSquared(Path.Last(), At) < FMath::Square(CyberlaneFxRead::Metres(LeastStepMetres))) {
      Path.Last() = At;
      Times.Last() = Now;
      return;
    }
    if (Path.Num() == MostSamples) DropOldest(1);
    Path.Add(At);
    Times.Add(Now);
  }

  void DropOldest(int32 Count) {
    Path.RemoveAt(0, Count, EAllowShrinking::No);
    Times.RemoveAt(0, Count, EAllowShrinking::No);
  }

  double Length() const {
    double Sum = 0.0;
    for (int32 Index = 1; Index < Path.Num(); ++Index) Sum += FVector::Dist(Path[Index - 1], Path[Index]);
    return Sum;
  }
};

struct FTrails {
  FTrail Slots[TrailCount];
  int32 NextHandle = 1;
  int32 Live = 0;

  FTrail* Running(int32 Tag) {
    if (Tag == 0) return nullptr;
    for (FTrail& Trail : Slots) {
      if (Trail.bRunning && Trail.Tag == Tag) return &Trail;
    }
    return nullptr;
  }
};
}  // namespace CyberlaneFxSocketTrails

int32 FCyberlaneFxRuntime::TrailStart(cl::view::EntityId Unit, FName Socket, const FCyberlaneFxTrail& Spec) {
  using namespace CyberlaneFxSocketTrails;
  // A drawn trail needs its pool's material; a hidden one is a record only.
  if (!Spec.bHidden && !CyberlaneFxMeshPools(*this).Material(Spec.Pool)) return 0;
  FTrails& Trails = Part<FTrails>();
  const double Now = Clock();
  const int32 Tag = KitTag(Spec.Tag);

  // The running trail of the same tag is extended; else the first trail that is not running; else the running one
  // whose sampling ends first.
  FTrail* Trail = Trails.Running(Tag);
  if (!Trail) {
    for (FTrail& Candidate : Trails.Slots) {
      if (!Candidate.bRunning) {
        Trail = &Candidate;
        break;
      }
      if (!Trail || Candidate.EndsForChoice() < Trail->EndsForChoice()) Trail = &Candidate;
    }
    // It starts with an empty path, or with what the running trail of the take-up tag sampled since the given time.
    const FTrail* Record = Trails.Running(KitTag(Spec.TakeUpTag));
    TArray<FVector, TInlineAllocator<MostSamples>> TakenPath;
    TArray<double, TInlineAllocator<MostSamples>> TakenTimes;
    for (int32 Index = 0; Record && Index < Record->Path.Num(); ++Index) {
      if (Record->Times[Index] < Spec.TakeUpSince) continue;
      TakenPath.Add(Record->Path[Index]);
      TakenTimes.Add(Record->Times[Index]);
    }
    Trail->Path = MoveTemp(TakenPath);
    Trail->Times = MoveTemp(TakenTimes);
  }
  Trail->Spec = Spec;
  Trail->Unit = Unit;
  Trail->Socket = Socket;
  Trail->Tag = Tag;
  Trail->bSamplesForEver = Spec.Record < 0.f;
  Trail->SamplingEnds = Now + FMath::Max(0.f, Spec.Record);
  Trail->bRunning = true;
  Trail->Handle = Trails.NextHandle++;
  return Trail->Handle;
}

void FCyberlaneFxRuntime::TrailStop(int32 Handle, float Fade) {
  using namespace CyberlaneFxSocketTrails;
  FTrails* Trails = Handle != 0 ? FindPart<FTrails>() : nullptr;
  if (!Trails) return;
  for (FTrail& Trail : Trails->Slots) {
    if (!Trail.bRunning || Trail.Handle != Handle) continue;
    if (Trail.Samples(Clock())) {
      Trail.bSamplesForEver = false;
      Trail.SamplingEnds = Clock();
    }
    Trail.Spec.Fade = Fade;
    return;
  }
}

int32 FCyberlaneFxRuntime::StepTrails() {
  using namespace CyberlaneFxSocketTrails;
  FTrails* Trails = FindPart<FTrails>();
  if (!Trails) return 0;
  const double Now = Clock();
  Trails->Live = 0;
  for (FTrail& Trail : Trails->Slots) {
    if (!Trail.bRunning) continue;
    double Leaving = 0.0;
    if (Trail.Samples(Now)) {
      // The socket's place is added (one that does not answer adds nothing); samples older than the window go.
      FVector At;
      if (Socket(Trail.Unit, Trail.Socket, At)) Trail.Add(At, Now);
      int32 TooOld = 0;
      while (TooOld < Trail.Times.Num() && Trail.Times[TooOld] < Now - Trail.Spec.Window) ++TooOld;
      if (TooOld > 0) Trail.DropOldest(TooOld);
    } else if (Trail.Spec.bHidden) {
      Trail.bRunning = false;  // a record ends with its sampling
      continue;
    } else {
      Leaving = (Now - Trail.SamplingEnds) / FMath::Max(ShortestFade, static_cast<double>(Trail.Spec.Fade));
      if (Leaving >= 1.0) {
        Trail.bRunning = false;
        continue;
      }
    }
    if (Trail.Spec.bHidden) continue;
    ++Trails->Live;
    if (Trail.Path.Num() < 2 || Trail.Length() < Trail.Spec.MinLength) continue;

    FCyberlaneFxStrip Ribbon;
    Ribbon.Pool = Trail.Spec.Pool;
    Ribbon.HalfWidth = Trail.Spec.HalfWidth;
    Ribbon.Order = CyberlaneFxOrder::SocketTrails;
    Ribbon.T = static_cast<float>(0.3 + 0.7 * Leaving);
    Ribbon.Mode = Trail.Spec.Mode;
    Ribbon.Intensity = Trail.Spec.Intensity;  // a trail's intensity is not scaled by the budget
    Ribbon.Team = Trail.Spec.Team;
    Ribbon.Accent = Trail.Spec.Accent;
    Strip(Ribbon, Trail.Path);
  }
  return Trails->Live;
}

int32 FCyberlaneFxRuntime::LiveTrails() const {
  const CyberlaneFxSocketTrails::FTrails* Trails = FindPart<CyberlaneFxSocketTrails::FTrails>();
  return Trails ? Trails->Live : 0;
}
