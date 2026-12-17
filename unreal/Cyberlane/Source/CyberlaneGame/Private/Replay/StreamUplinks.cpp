#include "StreamUplinks.h"

using namespace cl::view;

namespace {
void Say(std::vector<Event>& Events, double Now, EntityId Id, UplinkStep Step, const Vec2& At) {
  Uplink Beat;
  Beat.entity = Id;
  Beat.step = Step;
  Beat.pos = At;
  Events.push_back(Event{Now, -1, Beat});
}
}  // namespace

bool FCyberlaneStreamUplinks::Sample(double Now, Entity& Body, bool bChannels, double Remaining, double Total, std::vector<Event>& Events) {
  FChannel* Known = Tracked.Find(Body.id);
  if (bChannels) {
    Total = FMath::Max(0.1, Total);
    Remaining = FMath::Clamp(Remaining, 0.0, Total);
    const double Window = AnticipationWindow(Total);
    const bool bStarted = !Known;
    if (bStarted) {
      Known = &Tracked.Add(Body.id);
      Known->StartedAt = Now - (Total - Remaining);
      Say(Events, Now, Body.id, UplinkStep::Start, Body.pos);
    }
    Known->At = Body.pos;
    Known->Remaining = Remaining;
    Known->Progress = static_cast<float>(FMath::Clamp(1.0 - Remaining / Total, 0.0, 1.0));
    Known->bSeen = true;
    Body.action.kind = ActionKind::Uplink;
    Body.action.startedAt = Known->StartedAt;
    Body.action.endsAt = Now + Remaining;
    Body.action.progress = Known->Progress;
    Body.action.anticipation = Window > 1e-4 && Remaining <= Window ? static_cast<float>(FMath::Clamp(1.0 - Remaining / Window, 0.0, 1.0)) : 0.f;
    return bStarted;
  }
  if (!Known) return false;
  const float Dx = Body.pos.x - Known->At.x, Dy = Body.pos.y - Known->At.y;
  if (Body.action.kind != ActionKind::Dead && Dx * Dx + Dy * Dy > 64.f) {
    Say(Events, Now, Body.id, UplinkStep::Depart, Known->At);
    Say(Events, Now, Body.id, UplinkStep::Arrive, Body.pos);
  } else {
    Say(Events, Now, Body.id, UplinkStep::Break, Known->At);
  }
  Tracked.Remove(Body.id);
  return false;
}

void FCyberlaneStreamUplinks::Finish(double Now, TFunctionRef<bool(EntityId)> Died, std::vector<Event>& Events) {
  for (auto It = Tracked.CreateIterator(); It; ++It) {
    FChannel& Channel = It.Value();
    if (Channel.bSeen) {
      Channel.bSeen = false;
      continue;
    }
    if (Died(It.Key())) Say(Events, Now, It.Key(), UplinkStep::Break, Channel.At);
    else if (Channel.Remaining <= 0.35 || Channel.Progress >= 0.88f) Say(Events, Now, It.Key(), UplinkStep::Depart, Channel.At);
    It.RemoveCurrent();
  }
}
