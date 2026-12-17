/**
 * The graphics settings of the game: what the player chose, what is in force, who chose it, and the renderer's
 * status for the graphics panel (Settings.md section 4, settings/sheet.md section 2.2). One for the whole run,
 * across menu and matches. No browser file corresponds to it.
 */
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneSettingRegistry.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "CyberlaneSettingsSubsystem.generated.h"

/** The four presets of the twelve settings of the picture, and none of them. */
enum class ECyberlanePreset : uint8 {
  Low,
  Medium,
  High,
  /** Everything as delivered: the models as Meshy delivered them, traced light. */
  Ultra,
  /** The twelve chosen values match no preset. */
  Custom
};

/** Who chose the settings of the picture. */
enum class ECyberlaneChosenBy : uint8 {
  /** Nobody yet: the hardware chooses at this start. */
  Unset,
  /** The hardware, at the first start or for a new adapter. */
  Hardware,
  /** The player; nothing chooses over it again. */
  Player
};

/** The machine the hardware's choice was made for. */
struct FCyberlaneHardware {
  /** The adapter's name at the choice; empty before. */
  FString Adapter;
  /** The engine's benchmark indices (100 is the engine's reference machine); 0 when not measured. */
  float CpuIndex = 0.f;
  float GpuIndex = 0.f;
  /** The adapter can trace rays in hardware (Ultra needs it). */
  bool bRayTracing = false;
  ECyberlaneChosenBy By = ECyberlaneChosenBy::Unset;
};

/** What the graphics panel shows of the renderer. */
struct FCyberlaneRendererStatus {
  /** The adapter's name, "none" when the engine reports none. */
  FString Adapter;
  /** The driver's version as the engine reports it. */
  FString Driver;
  /** No graphics chip draws (a software rasteriser). */
  bool bSoftware = false;
  /** The preset whose twelve values are all in force, else Custom. */
  ECyberlanePreset Preset = ECyberlanePreset::High;
  /** A frame-time figure exists (this match's, or the last match's in the menu). */
  bool bMeasured = false;
  float AverageMs = 0.f;
  float P95Ms = 0.f;
};

/** The id of a setting and the level that came into force (an index into its options). */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnCyberlaneSettingChanged, FName, int32);

UCLASS()
class CYBERLANESETTINGS_API UCyberlaneSettingsSubsystem : public UGameInstanceSubsystem {
  GENERATED_BODY()

public:
  /** Defaults, then the stored choice, the hardware's choice if due, the command line's test values, then every setting in force. */
  virtual void Initialize(FSubsystemCollectionBase& Collection) override;
  /** The level in force; 0 for an unknown id. */
  int32 Level(FName Id) const;
  /** The level chosen (what the menu shows); for `display.resolution`, `desktop` is the desktop's mode. */
  int32 Chosen(FName Id) const;
  /** The choices of a setting in the menu's order; the monitor's modes for `display.resolution`; empty for an unknown id. */
  TArray<FCyberlaneOption> Options(FName Id) const;
  /** The player chooses a level: stored at once, in force at once or when its time comes (`When`). */
  void Choose(FName Id, int32 Level);
  /** The player chooses a preset for the twelve settings of the picture; nothing for Custom. */
  void ChoosePreset(ECyberlanePreset Preset);
  /** The preset whose twelve values all equal the chosen ones, else Custom. */
  ECyberlanePreset Preset() const;
  /** A match's loading starts: the frame-time figure of the frames so far is kept, waiting `NextMatch` settings come into force. */
  void BeginMatch();
  /** The ids, in the menu's order, whose choice waits for `When`. */
  TArray<FName> Waiting(ECyberlaneApply When) const;
  FCyberlaneHardware Hardware() const;
  /** The renderer and the frame-time figure (this match's from 10 frames on, else the last match's). */
  FCyberlaneRendererStatus Status() const;
  /** One drawn frame's time; 0 and more than a second are no frame. */
  void NoteFrame(double Seconds);
  /** The fifteen ids in the menu's order (settings/sheet.md section 4.5). */
  static const TArray<FName>& MenuOrder();
  /** A setting's level came into force with another level than before. */
  FOnCyberlaneSettingChanged OnChanged;

private:
  /** Store.cpp: reads the section `Cyberlane` of GameUserSettings.ini over what is there; writes nothing. */
  void Load();
  /** Store.cpp: writes the section and flushes the file. */
  void Save() const;
  /** HardwareChoice.cpp: the engine's benchmark chooses a preset for the twelve settings of the picture, and saves. */
  void ChooseByHardware();
  /** The chosen level comes into force: applied and told to listeners if it differs from the level in force. */
  void Enforce(FName Id);
  /** The test values of the command line (`-CyberlanePreset=`, `-CyberlaneSetting=<id>=<value>`); never stored by themselves. */
  void TakeCommandLine();
  /** A setting's options without a copy (`ResolutionChoices` for `display.resolution`); null for an unknown id. */
  const TArray<FCyberlaneOption>* ChoicesOf(FName Id) const;
  /** The index of a value among a setting's options, INDEX_NONE if it is none of them. */
  int32 IndexOf(FName Id, FName Value) const;
  /** RendererStatus.cpp: the frame-time figure of the frames so far becomes the last match's and is stored (from 10 frames on). */
  void KeepFrameFigure();
  /** Presets.cpp: the value a preset gives a setting of the picture; NAME_None for any other id and for Custom. */
  static FName PresetValue(ECyberlanePreset Preset, FName Id);
  /** The chosen option's value per id (what the menu shows and the store holds). */
  TMap<FName, FName> ChosenValue;
  /** The level in force per id (what the modules read). */
  TMap<FName, int32> InForce;
  /** `display.resolution`'s options, read from the monitor once at the start, and the one of the desktop's size (else the last). */
  TArray<FCyberlaneOption> ResolutionChoices;
  int32 DesktopChoice = 0;
  FCyberlaneHardware Machine;
  /** The last 240 frame times in milliseconds, a ring once full; `FrameNext` is the slot the next one takes. */
  TArray<float> FrameMs;
  int32 FrameNext = 0;
  /** The last match's frame-time figure, as stored. */
  float LastAverageMs = 0.f;
  float LastP95Ms = 0.f;
  bool bLastMeasured = false;
};
