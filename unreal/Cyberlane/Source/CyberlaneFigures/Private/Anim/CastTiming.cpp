// Cast release alignment and dash coils, from Figures.md §4.4.
#include "CastTiming.h"
#include "Animation/AnimSequence.h"
#include "CyberlaneFigureTable.h"
#include "UObject/SoftObjectPath.h"
#include "client/view/entities.h"

namespace CastTiming {
namespace {
const FName Line(TEXT("cast_line")), Cone(TEXT("cast_cone")), Point(TEXT("cast_point")), Target(TEXT("cast_target")), Dash(TEXT("dash")),
    Self(TEXT("cast_self"));
const FName Halo(TEXT("halo")), Oma(TEXT("oma"));
const FName CastMarker(TEXT("cast")), GoMarker(TEXT("go")), LandMarker(TEXT("land"));

FName ClipFor(const cl::view::Action& Action) {
  using cl::view::AimShape;
  if (Action.kind == cl::view::ActionKind::Dash) return Dash;
  switch (Action.shape) {
    case AimShape::Line:
      return Line;
    case AimShape::Cone:
      return Cone;
    case AimShape::Circle:
      return Point;
    case AimShape::Target:
      return Target;
    case AimShape::Move:
      return Dash;
    case AimShape::Nova:  // §4.4 omits Nova. Its reference figureAnim.ts::castClipFor groups it with Self.
    case AimShape::Self:
    case AimShape::None:
      return Self;
  }
  return NAME_None;
}

float Marker(const FCyberlaneClipInfo& Info, FName Key, float Default, float Maximum) {
  const float* Value = Info.Markers.Find(Key);
  return Value && *Value >= 0.f && *Value <= Maximum ? *Value : FMath::Min(Default, Maximum);
}

FCyberlaneCastPlay PlanDash(const FCyberlaneClipInfo& Info, FName Figure, const cl::view::Action& Action, float Speed, float Windup,
                            float SinceRelease) {
  // The shared dash clip in §4.1 supplies both marker defaults.
  constexpr float DefaultGo = 0.06f, DefaultLand = 0.3f;
  const float Land = Marker(Info, LandMarker, DefaultLand, MAX_flt);
  const float Go = Marker(Info, GoMarker, DefaultGo, Land);
  const bool bCoils = Figure == Halo || Figure == Oma;
  if (SinceRelease < 0.f) {
    if (!bCoils || Windup <= 0.f || SinceRelease < -Windup) return {Dash, 0.f, 0.f, false};
    const float Rate = Go / Windup;
    return {Dash, (Windup + SinceRelease) * Rate, Rate, false};
  }

  if (bCoils && Action.kind != cl::view::ActionKind::Dash) {
    constexpr float HaloCreep = 0.06f, HaloRate = 0.22f;
    constexpr float HaloWait = 0.45f, HaloMovingWait = 0.15f, OmaWait = 0.22f;
    // Speed classes from §4.2, in metres per second. The creep rate is in clip seconds per second.
    constexpr float MovingSpeed = 0.35f, JumpSpeed = 45.f;
    const bool bMoving = Speed > MovingSpeed && Speed < JumpSpeed;
    const float Wait = Figure == Oma ? OmaWait : (bMoving ? HaloMovingWait : HaloWait);
    if (Figure == Oma) return {Dash, Go, 0.f, SinceRelease >= Wait};
    const float Limit = FMath::Min(Go + HaloCreep, Land);
    const float Time = FMath::Min(Go + HaloRate * SinceRelease, Limit);
    const bool bEnded = SinceRelease >= Wait;
    return {Dash, Time, Time < Limit && !bEnded ? HaloRate : 0.f, bEnded};
  }

  // Dash.startedAt dates the travel when the action has no separate release.
  // Continuing HALO from its last coil pose also requires that body's previous cast sample.
  const float Time = FMath::Min(Land, Go + SinceRelease);
  return {Dash, Time, Time < Land ? 1.f : 0.f, Time >= Land};
}
}  // namespace
}  // namespace CastTiming

FCyberlaneCastPlay CyberlanePlanCast(const FCyberlaneModelInfo& Model, FName Figure, const cl::view::Action& Action, float Speed, double Now) {
  using namespace CastTiming;
  // §4.4 needs the PredictionRetracted serial for this entity from FCyberlaneOperativeBody::Apply's frame.
  // The frozen declaration accepts only the current action, whose predicted bit also clears on confirmation.
  const FName Name = ClipFor(Action);
  const FCyberlaneClipInfo* Info = Model.Clip(Name);
  if (!Info || Info->Asset.IsEmpty()) return {Name, 0.f, 0.f, true};

  const double Release = Action.releaseAt != 0.0 ? Action.releaseAt : Action.startedAt;
  const float Windup = static_cast<float>(FMath::Max(0.0, Release - Action.startedAt));
  const float SinceRelease = static_cast<float>(Now - Release);
  if (Name == Dash) return PlanDash(*Info, Figure, Action, Speed, Windup, SinceRelease);

  const FSoftObjectPath Path(Info->Asset);
  UObject* Asset = Path.ResolveObject();
  const UAnimSequence* Sequence = Cast<UAnimSequence>(Asset ? Asset : Path.TryLoad());
  const float Length = Sequence ? Sequence->GetPlayLength() : 0.f;
  if (Length <= 0.f) return {Name, 0.f, 0.f, true};
  constexpr float CastMarkerFraction = 0.4f;  // §4.1
  const float At = Marker(*Info, CastMarker, CastMarkerFraction * Length, Length);
  if (SinceRelease >= 0.f) {
    const bool bEnded = SinceRelease >= Length - At;
    return {Name, FMath::Min(Length, At + SinceRelease), bEnded ? 0.f : 1.f, bEnded};
  }

  constexpr float MinCastRate = 0.35f;
  float Rate = 1.f;
  if (Figure == Oma && Windup > 0.f) {
    // A changed release can be retimed continuously only from the previous pose and sample time
    // held by this operative for this serial. The frozen planner receives neither.
    constexpr float MinRate = 0.25f, MaxStartRate = 2.6f;
    Rate = FMath::Clamp(At / Windup, MinRate, MaxStartRate);
  } else if (Windup > At) {
    Rate = FMath::Max(MinCastRate, At / Windup);
  }
  const float Lead = FMath::Min(Windup, At / Rate);
  const double PlayFrom = Release - Lead;
  const float StartPose = FMath::Max(0.f, At - Lead * Rate);
  if (Now < PlayFrom) return {Name, StartPose, 0.f, false};
  const float Elapsed = static_cast<float>(Now - PlayFrom);
  return {Name, FMath::Min(At, StartPose + Elapsed * Rate), Rate, false};
}
