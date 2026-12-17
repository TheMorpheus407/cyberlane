#include "UplinkPose.h"

using cl::view::ActionKind;

namespace {
const FName ClipDepart("uplink_depart"), ClipArrive("uplink_arrive"), MarkerLand("land");
}

void FCyberlaneUplinkPoses::TakeBeats(const cl::view::Frame& Frame) {
  for (auto It = States.CreateIterator(); It; ++It)
    if (!Frame.find(It.Key())) It.RemoveCurrent();
  for (const cl::view::Event& Beat : Frame.events) {
    const cl::view::Uplink* Link = std::get_if<cl::view::Uplink>(&Beat.beat);
    if (!Link || Link->step != cl::view::UplinkStep::Arrive || !Frame.find(Link->entity)) continue;
    FState& State = States.FindOrAdd(Link->entity);
    State.ArrivedAt = Frame.now;
    State.Departure = 0.f;
    ++State.Arrivals;
  }
}

bool FCyberlaneUplinkPoses::Wish(const FCyberlaneModelInfo& Model, const cl::view::Entity& Body, double Now, FCyberlaneClipLength Length, FCyberlaneClipWish& Out) {
  const cl::view::Action& A = Body.action;
  FState* State = States.Find(Body.id);
  if (A.kind == ActionKind::Dead || A.kind == ActionKind::Spawn) {
    if (State) States.Remove(Body.id);
    return false;
  }
  if (State && State->ArrivedAt >= 0.0) {
    const double Since = Now - State->ArrivedAt;
    const float Len = Length(ClipArrive);
    const FCyberlaneClipInfo* Info = Model.Clip(ClipArrive);
    const float* LandAt = Info ? Info->Markers.Find(MarkerLand) : nullptr;
    const bool bMoving = Body.speed > 0.35f && Body.speed < 45.f;
    if (Since >= Len || (bMoving && Since > (LandAt ? *LandAt : 0.14f) + 0.08f)) {
      State->ArrivedAt = -1.0;
    } else {
      Out = FCyberlaneClipWish();
      Out.Clip = ClipArrive;
      // The serial tells one arrival from the next; it is kept apart from the actions' serials.
      Out.Serial = 0x40000000u + State->Arrivals;
      Out.bTimed = true;
      Out.Time = static_cast<float>(FMath::Max(0.0, Since));
      return true;
    }
  }
  if (A.kind != ActionKind::Uplink) {
    if (State) State->Departure = 0.f;
    return false;
  }
  // The anticipation is an estimate and may waver by a frame: a departure that has begun does not go back.
  if (!State && A.anticipation <= 0.01f) return false;
  if (!State) State = &States.Add(Body.id);
  State->Departure = FMath::Max(State->Departure, A.anticipation);
  const float Len = Length(ClipDepart);
  if (State->Departure <= 0.01f || Len <= 0.f) return false;
  Out = FCyberlaneClipWish();
  Out.Clip = ClipDepart;
  Out.Serial = A.serial;
  Out.bTimed = true;
  Out.Time = FMath::Min(Len - 1e-4f, State->Departure * Len);
  return true;
}
