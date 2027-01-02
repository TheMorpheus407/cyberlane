/** Graphics setting registry from docs/unreal/modules/Settings.md section 4. Browser files: none. */
#pragma once
#include "CoreMinimal.h"
#include "CyberlaneRegistry.h"

/** One choice in a graphics setting's menu row. */
struct FCyberlaneOption {
  /** Value identifying this choice. */
  FName Value;
  /** Label shown for the choice. */
  FText Label;
};

/** When the chosen level comes into force. */
enum class ECyberlaneApply : uint8 {
  /** Apply as soon as the choice is made. */
  Now,
  /** Apply when the next match starts loading. */
  NextMatch,
  /** Apply when the game restarts. */
  Restart
};

/** One setting: its id, its options and how it is applied (Settings/<Name>.cpp). */
struct FCyberlaneSettingEntry {
  /** Category in the settings screen, graphics for every setting of this module. */
  FName Category;
  /** Title of the row. */
  FText Label;
  /** Cost line, empty for none. */
  FText Cost;
  /** Choices in menu order. A level is a zero-based index into these options. */
  TArray<FCyberlaneOption> Options;
  /** Value of the option in force before anything is chosen. */
  FName Default;
  /** When the chosen option comes into force. */
  ECyberlaneApply When = ECyberlaneApply::Now;
  /** Applies the level that comes into force, given its index in Options. */
  TFunction<void(int32 Level)> Apply;
  /** The options are whole numbers, ascending after a first one that stands for none: the menu offers a field to type one into. */
  bool bNumber = false;
};
/** Graphics settings keyed by id. */
using FCyberlaneSettingRegistry = TCyberlaneRegistry<FCyberlaneSettingEntry>;
/** Returns the registry of graphics settings. */
CYBERLANE_DECLARE_REGISTRY(CYBERLANESETTINGS_API, Setting)
