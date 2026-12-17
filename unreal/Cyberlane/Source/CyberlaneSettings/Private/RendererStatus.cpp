// What the graphics panel shows of the renderer (settings/sheet.md section 7; C/menu/graphicsPanel.ts:16-47,
// C/game/render/rendererInfo.ts:84-147): the adapter, its driver, whether a graphics chip draws at all, the preset
// in force, and the frame-time figure: the last 240 frame times, no figure before 10, the mean and the value at
// index floor(count x 0.95) of the sorted times. The panel's wording and its refresh are the interface's.
#include "CyberlaneSettingsSubsystem.h"
#include "RHIGlobals.h"

namespace RendererStatus {
constexpr int32 Window = 240;
constexpr int32 FewestFrames = 10;
constexpr double LongestFrameMs = 1000.0;

/**
 * A software rasteriser by its adapter name: Mesa's (llvmpipe, lavapipe, softpipe), SwiftShader, and Windows' WARP
 * ("Microsoft Basic Render Driver"). The browser matched renderer strings (sheet section 3); these are the names
 * the engine reports for the same drivers.
 */
bool IsSoftware(const FString& Adapter) {
  static const TCHAR* const Names[] = {TEXT("llvmpipe"), TEXT("lavapipe"), TEXT("softpipe"), TEXT("swiftshader"), TEXT("basic render"), TEXT("warp")};
  for (const TCHAR* Name : Names) {
    if (Adapter.Contains(Name, ESearchCase::IgnoreCase)) return true;
  }
  return false;
}
}  // namespace RendererStatus

FCyberlaneRendererStatus UCyberlaneSettingsSubsystem::Status() const {
  using namespace RendererStatus;
  FCyberlaneRendererStatus Result;
  Result.Adapter = GRHIAdapterName.IsEmpty() ? FString(TEXT("none")) : GRHIAdapterName;
  Result.Driver = GRHIAdapterUserDriverVersion.IsEmpty() ? GRHIAdapterInternalDriverVersion : GRHIAdapterUserDriverVersion;
  Result.bSoftware = IsSoftware(Result.Adapter);

  // The preset in force: all twelve levels in force are one preset's values (a choice waiting for the next match
  // can leave a mix of two).
  Result.Preset = ECyberlanePreset::Custom;
  for (int32 Column = 0; Column < static_cast<int32>(ECyberlanePreset::Custom); ++Column) {
    const ECyberlanePreset Candidate = static_cast<ECyberlanePreset>(Column);
    bool bAll = true;
    for (FName Id : MenuOrder()) {
      const FName Wanted = PresetValue(Candidate, Id);
      const TArray<FCyberlaneOption>* Choices = ChoicesOf(Id);
      if (!Wanted.IsNone() && (!Choices || !Choices->IsValidIndex(Level(Id)) || (*Choices)[Level(Id)].Value != Wanted)) {
        bAll = false;
        break;
      }
    }
    if (bAll) {
      Result.Preset = Candidate;
      break;
    }
  }

  if (FrameMs.Num() < FewestFrames) {
    Result.bMeasured = bLastMeasured;
    Result.AverageMs = LastAverageMs;
    Result.P95Ms = LastP95Ms;
    return Result;
  }
  TArray<float, TInlineAllocator<Window>> Sorted(FrameMs);
  Sorted.Sort();
  double Sum = 0.0;
  for (float Ms : Sorted) Sum += Ms;
  Result.bMeasured = true;
  Result.AverageMs = static_cast<float>(Sum / Sorted.Num());
  Result.P95Ms = Sorted[FMath::FloorToInt32(Sorted.Num() * 0.95)];
  return Result;
}

void UCyberlaneSettingsSubsystem::NoteFrame(double Seconds) {
  using namespace RendererStatus;
  const double Ms = Seconds * 1000.0;
  if (!(Ms > 0.0 && Ms <= LongestFrameMs)) return;
  if (FrameMs.Num() < Window) {
    FrameMs.Add(static_cast<float>(Ms));
  } else {
    FrameMs[FrameNext] = static_cast<float>(Ms);
  }
  FrameNext = (FrameNext + 1) % Window;
}

void UCyberlaneSettingsSubsystem::KeepFrameFigure() {
  if (FrameMs.Num() >= RendererStatus::FewestFrames) {
    const FCyberlaneRendererStatus Figure = Status();
    LastAverageMs = Figure.AverageMs;
    LastP95Ms = Figure.P95Ms;
    bLastMeasured = true;
    Save();
  }
  FrameMs.Reset();
  FrameNext = 0;
}
