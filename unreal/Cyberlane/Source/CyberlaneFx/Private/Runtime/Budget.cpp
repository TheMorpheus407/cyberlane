// The effect runtime's density budget: how much of every effect's count and strength is drawn while many effects
// are live. docs/unreal/modules/fx/shared.md, "Budget.cpp"; Fx.md, section 5.5.
// Browser reference: sudoFx/sudoFxManager.ts:87-88, 186-188, 397-405.
#include "CyberlaneFxRuntime.h"

namespace CyberlaneFxBudget {
// load = max(live meshes / 26, live sparks / 320). The spark divisor was set for the browser's pool of 512 sparks
// and stays as it is with Unreal's larger pool (the sheet).
constexpr float MeshesAtFullLoad = 26.f;
constexpr float SparksAtFullLoad = 320.f;
// Above a load of 0.7 the target falls by 0.65 per unit of load, down to the floor 0.45.
constexpr float LoadKnee = 0.7f;
constexpr float FallPerLoad = 0.65f;
constexpr float Floor = 0.45f;
// budget += (target - budget) x min(1, dt x 8), every frame.
constexpr float EasePerSecond = 8.f;
// ScaledCount never goes below two of anything.
constexpr int32 LeastCount = 2;

/** The budget of a runtime; it starts at 1. */
struct FLevel {
  float Value = 1.f;
};
}  // namespace CyberlaneFxBudget

float FCyberlaneFxRuntime::Budget() const {
  const CyberlaneFxBudget::FLevel* Level = FindPart<CyberlaneFxBudget::FLevel>();
  return Level ? Level->Value : 1.f;
}

int32 FCyberlaneFxRuntime::ScaledCount(int32 Count) const {
  return FMath::Max(CyberlaneFxBudget::LeastCount, FMath::RoundToInt(Count * Budget()));
}

void FCyberlaneFxRuntime::StepBudget(int32 LiveMeshes, int32 LiveSparks, float DeltaSeconds) {
  using namespace CyberlaneFxBudget;
  const float Load = FMath::Max(LiveMeshes / MeshesAtFullLoad, LiveSparks / SparksAtFullLoad);
  const float Target = Load > LoadKnee ? FMath::Max(Floor, 1.f - (Load - LoadKnee) * FallPerLoad) : 1.f;
  float& Value = Part<FLevel>().Value;
  Value += (Target - Value) * FMath::Min(1.f, FMath::Max(0.f, DeltaSeconds) * EasePerSecond);
}
