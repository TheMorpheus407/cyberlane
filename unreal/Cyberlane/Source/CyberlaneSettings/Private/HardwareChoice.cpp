// The first start: the hardware chooses (Settings.md section 3, settings/sheet.md section 5). The browser drew a test
// scene and scored passes per second (Q/game/render/gpuProbe.ts, graphicsChoice.ts, C/game/render/rendererInfo.ts);
// here the engine's own benchmark measures, as `scalability auto` does, and the engine's own mapping of its graphics
// index turns that into a level. The browser's thresholds (250, 90, 25) belong to its probe and are not used.
//
// The rules, in the browser's order: a renderer that is no graphics chip gets Low and is not measured; without a
// measurement the adapter's class decides (integrated Medium, any other chip High); otherwise the measurement; and
// Ultra needs ray tracing in hardware, without it the best is High. When it runs (first start, new adapter while the
// choice is still the hardware's) is Initialize's.
#include "CyberlaneSettingsLog.h"
#include "CyberlaneSettingsSubsystem.h"
#include "Misc/App.h"
#include "PresetNames.h"
#include "RHIGlobals.h"
#include "RenderUtils.h"
#include "Scalability.h"

namespace HardwareChoice {
/**
 * The preset of a measured machine: the level the engine's mapping gives its global illumination group, which is
 * the most expensive part of the night (Lumen) and is set from the graphics index alone (BaseScalability.ini,
 * `PerfIndexThresholds_GlobalIlluminationQuality="GPU 18 42 115"`). The groups the engine also weighs by the
 * processor's index are not used: a busy processor at the first start must not take the light from a fast card.
 */
ECyberlanePreset MeasuredPreset(const Scalability::FQualityLevels& Measured) {
  return static_cast<ECyberlanePreset>(FMath::Clamp(Measured.GlobalIlluminationQuality, 0, static_cast<int32>(ECyberlanePreset::Ultra)));
}
}  // namespace HardwareChoice

void UCyberlaneSettingsSubsystem::ChooseByHardware() {
  using namespace HardwareChoice;
  const FCyberlaneRendererStatus Renderer = Status();
  FCyberlaneHardware Found;
  Found.Adapter = Renderer.Adapter;
  Found.By = ECyberlaneChosenBy::Hardware;

  ECyberlanePreset Chosen = ECyberlanePreset::Low;
  const bool bChip = FApp::CanEverRender() && !GRHIAdapterName.IsEmpty() && !Renderer.bSoftware;
  if (bChip) {
    Found.bRayTracing = IsRayTracingAllowed();
    Chosen = GRHIDeviceIsIntegrated ? ECyberlanePreset::Medium : ECyberlanePreset::High;
    const Scalability::FQualityLevels Measured = Scalability::BenchmarkQualityLevels();
    if (Measured.CPUBenchmarkResults > 0.f && Measured.GPUBenchmarkResults > 0.f) {
      Found.CpuIndex = Measured.CPUBenchmarkResults;
      Found.GpuIndex = Measured.GPUBenchmarkResults;
      Chosen = MeasuredPreset(Measured);
    } else {
      UE_LOG(LogCyberlaneSettings, Warning, TEXT("The engine's benchmark gave no result on %s: the adapter's class chooses."), *Found.Adapter);
    }
    // The engine's index is far off its own scale on this generation (100 is its "good card"; an RTX 5090 gave
    // 83,220 and 109,923 in two starts), so the measured level is 3 for nearly every card. An integrated chip,
    // which the browser's probe put at Medium (sheet section 5), stays there until thresholds are measured.
    if (GRHIDeviceIsIntegrated && Chosen > ECyberlanePreset::Medium) Chosen = ECyberlanePreset::Medium;
    if (Chosen == ECyberlanePreset::Ultra && !Found.bRayTracing) Chosen = ECyberlanePreset::High;
  }

  for (FName Id : MenuOrder()) {
    const FName Value = PresetValue(Chosen, Id);
    if (!Value.IsNone()) ChosenValue.Add(Id, Value);
  }
  Machine = MoveTemp(Found);
  Save();
  UE_LOG(LogCyberlaneSettings, Display, TEXT("CYBERLANE settings: the hardware chose %s for %s (graphics index %.0f, processor index %.0f, ray tracing %s%s)"),
         PresetNames::Of(Chosen), *Machine.Adapter, Machine.GpuIndex, Machine.CpuIndex, Machine.bRayTracing ? TEXT("yes") : TEXT("no"),
         bChip ? TEXT("") : TEXT("; no graphics chip draws"));
}

FCyberlaneHardware UCyberlaneSettingsSubsystem::Hardware() const {
  return Machine;
}
