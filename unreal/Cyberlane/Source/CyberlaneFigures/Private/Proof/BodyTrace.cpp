#include "BodyTrace.h"
#include "Animation/AnimSequence.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneTrace, Log, All);

namespace {
struct FTraced {
  bool bAll = false;
  TSet<int32> Ids;
  FTraced() {
    FString List;
    if (!FParse::Value(FCommandLine::Get(), TEXT("CyberlaneTrace="), List, false)) return;
    bAll = List == TEXT("all");
    TArray<FString> Parts;
    List.ParseIntoArray(Parts, TEXT(","));
    for (const FString& Part : Parts) Ids.Add(FCString::Atoi(*Part));
  }
};
const FTraced& Traced() {
  static const FTraced Value;
  return Value;
}
const TCHAR* KindName(cl::view::ActionKind Kind) {
  switch (Kind) {
    case cl::view::ActionKind::Attack: return TEXT("attack");
    case cl::view::ActionKind::Cast: return TEXT("cast");
    case cl::view::ActionKind::Channel: return TEXT("channel");
    case cl::view::ActionKind::Uplink: return TEXT("uplink");
    case cl::view::ActionKind::Dash: return TEXT("dash");
    case cl::view::ActionKind::Spawn: return TEXT("spawn");
    case cl::view::ActionKind::Stunned: return TEXT("stunned");
    case cl::view::ActionKind::Displaced: return TEXT("displaced");
    case cl::view::ActionKind::Dead: return TEXT("dead");
    case cl::view::ActionKind::Move: return TEXT("move");
    case cl::view::ActionKind::Idle: return TEXT("idle");
    default: return TEXT("other");
  }
}
}  // namespace

bool CyberlaneTraces(int32 Id) {
  const FTraced& T = Traced();
  return T.bAll || T.Ids.Contains(Id);
}

void CyberlaneTraceBody(double Now, int32 Id, FName Model, const cl::view::Action& Action, float Speed,
                        const FCyberlaneClipWish& Wish, const TArray<FCyberlaneClipTrack>& Tracks) {
  if (!CyberlaneTraces(Id)) return;
  FString Playing;
  for (const FCyberlaneClipTrack& Track : Tracks)
    Playing += FString::Printf(TEXT(" %s@%.3f*%.2f"), Track.Sequence ? *Track.Sequence->GetName() : TEXT("none"), Track.Time, Track.Weight);
  UE_LOG(LogCyberlaneTrace, Display, TEXT("CYBERLANE trace t=%.4f frame=%llu id=%d %s action=%s serial=%u prog=%.3f ant=%.3f release=%.4f combo=%d reach=%.2f speed=%.2f wish=%s@%.3f%s |%s"),
         Now, static_cast<unsigned long long>(GFrameCounter), Id, *Model.ToString(), KindName(Action.kind), Action.serial, Action.progress, Action.anticipation,
         Action.releaseAt, Action.combo, Action.reach, Speed, *Wish.Clip.ToString(), Wish.Time, Wish.bTimed ? TEXT("t") : TEXT("l"), *Playing);
}
