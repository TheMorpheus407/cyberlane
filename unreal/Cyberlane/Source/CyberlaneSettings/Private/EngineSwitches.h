// The engine's side of the graphics settings, shared by the fifteen files of Private/Settings and the subsystem.
//
// One rule holds for everything here: what the engine keeps a record of itself (its scalability groups, the frame
// limit, the window's mode and size, vertical sync: UGameUserSettings) is written into that record as well as put in
// force. The engine puts its record in force again whenever code calls UGameUserSettings::ApplySettings or
// ApplyNonResolutionSettings (the engine itself at its start); with the record kept equal to the levels in force,
// that never undoes a player's choice. (The console's `scalability` sets the groups past the record; the launcher's
// `scalability auto` at a first start is such a call.) One exception: the record of the frame limit is the player's own
// number, while the display's rate may hold less in force (FramePacing.cpp); code that made either
// call would have to put the frame limit in force again.
//
// Console variables that are no group of the engine's are set at the engine's priority for a player's game settings
// (ECVF_SetByGameOverride): above the groups, the project's DefaultEngine.ini and device profiles (the project names
// anti-aliasing and traced light there, and a lower priority is ignored), below the command line and the console.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneSettingRegistry.h"

class UGameUserSettings;

namespace EngineSwitches {
/** `Category` of every setting of this module. */
inline constexpr const TCHAR* Graphics = TEXT("graphics");

/** The one setting whose options are the monitor's modes rather than registered ones. */
FName ResolutionSetting();

/** One choice of a menu row (`Value` as stored, `Label` as shown). */
FCyberlaneOption Option(const TCHAR* Value, const TCHAR* Label);

/** Sets a console variable at the priority of a player's game setting; an unknown name is logged once and changes nothing. */
void SetVariable(const TCHAR* Name, int32 Value);
void SetVariable(const TCHAR* Name, float Value);

/** The scalability groups of Unreal's that settings of this module drive. */
enum class EGroup : uint8 { Texture, Shadow, GlobalIllumination, Reflection, Effects };

/** Puts one scalability group at a level (0 low to 3 epic) in force and into the engine's record. */
void SetGroup(EGroup Group, int32 Level);

/** Puts the render scale in force (`sg.ResolutionQuality`, percent of the window's pixels per axis) and records it. */
void SetResolutionScale(float Percent);

/** Puts the player's frame limit in force (`t.MaxFPS`; 0 = none) and records it (FramePacing.cpp). */
void SetFrameLimit(float FramesPerSecond);

/** Turns vertical sync on or off and records it; on Linux also holds the rate of the window's display (FramePacing.cpp). */
void SetVerticalSync(bool bOn);

/** The rate that vertical sync holds on Linux for a display of this rate; 60, the engine's own, where it is not known (0). */
float RateOf(float Known);

/** The frame limit out of the player's and the display's, 0 for none: the lower one that is set. */
float LimitOf(float Player, float Display);

/** The engine's record of the player's video settings; null while the engine has none (a commandlet). */
UGameUserSettings* UserSettings();

/** The game's window exists (the subsystem starts before it: until then a window setting is only recorded). */
bool HasGameWindow();

/** Writes the engine's record to the user settings file (the subsystem once after its start, a setting while the game runs). */
void SaveRecord();

/**
 * Applies the record's window mode and resolution to the game's window and saves the record, once the window
 * exists. Before that the record alone holds the choice, and the engine makes its window from it at the next start.
 */
void ApplyWindow();

/**
 * The sizes `display.resolution` offers, ascending by width, then height, each once; read once and kept for the run.
 * The monitor's full-screen modes where the graphics interface lists them (Vulkan lists none); otherwise the
 * desktop's size, each monitor's own and the usual sizes that fit the primary display; without any display the
 * window's present size. Never empty while a window has a size.
 */
const TArray<FIntPoint>& DisplayModes();

/** `display.resolution`'s choice of a mode: value `2560x1440`, label "2560 × 1440". */
FCyberlaneOption ModeOption(FIntPoint Mode);

/** The primary display's resolution (the value `desktop` stands for). */
FIntPoint DesktopResolution();
}  // namespace EngineSwitches
