// The effect runtime's scheduler: calls stored for a time on the effect clock and run on the first frame at or after
// it. docs/unreal/modules/fx/shared.md, "Scheduler.cpp"; Fx.md, section 5 ("A frame": the scheduled calls run before
// the pools are stepped). Browser reference: sudoFx/sudoFxManager.ts:168-171, 383-390.
#include "CyberlaneFxRuntime.h"

namespace CyberlaneFxScheduler {
struct FCall {
  double DueAt = 0.0;
  FName Kit;  // the kit that scheduled it: its tags stay its own when the call runs
  TFunction<void(FCyberlaneFxRuntime&)> Then;
};

/** The stored calls of a match, in the order of their storing. No limit on their number (the sheet). */
struct FCalls {
  TArray<FCall> Stored;
};
}  // namespace CyberlaneFxScheduler

void FCyberlaneFxRuntime::Schedule(double DueAt, TFunction<void(FCyberlaneFxRuntime&)> Then) {
  MatchPart<CyberlaneFxScheduler::FCalls>().Stored.Add({DueAt, PlayingKit(), MoveTemp(Then)});
}

void FCyberlaneFxRuntime::RunScheduled() {
  using namespace CyberlaneFxScheduler;
  FCalls* Calls = FindPart<FCalls>();
  if (!Calls || Calls->Stored.IsEmpty()) return;
  const double Now = Clock();
  // What is due is taken out first, walking from the end (calls due in the same frame run in reverse order of their
  // storing, as the browser's did): a call that schedules another leaves that one for the next frame, and nothing is
  // dropped for being late.
  TArray<FCall, TInlineAllocator<16>> Due;
  for (int32 Index = Calls->Stored.Num() - 1; Index >= 0; --Index) {
    if (Now < Calls->Stored[Index].DueAt) continue;
    Due.Add(MoveTemp(Calls->Stored[Index]));
    Calls->Stored.RemoveAt(Index, EAllowShrinking::No);
  }
  // Each runs with the frame's clock: what it emits is born on this frame, not at its DueAt.
  for (FCall& Call : Due) {
    FKitScope Scope(*this, Call.Kit);
    Call.Then(*this);
  }
}
