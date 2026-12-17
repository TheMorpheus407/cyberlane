// The presets' names in the module's own texts: the log, the command line's `-CyberlanePreset=`, the proofs' files.
// The menu's names are the interface's (settings/sheet.md section 7).
#pragma once

#include "CyberlaneSettingsSubsystem.h"

namespace PresetNames {
/** "low", "medium", "high", "ultra", "custom". */
inline const TCHAR* Of(ECyberlanePreset Preset) {
  static const TCHAR* const Names[] = {TEXT("low"), TEXT("medium"), TEXT("high"), TEXT("ultra"), TEXT("custom")};
  return Names[static_cast<int32>(Preset)];
}
}  // namespace PresetNames
