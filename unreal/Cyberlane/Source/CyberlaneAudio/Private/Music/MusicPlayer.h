/** The music: menu themes, the four stems, the beds, the end of a match. Audio.md section 3.1, audio/sheet.md section 5.
 *  Browser: A/musicPlayer.ts, A/musicDirector.ts:77-82. Mode, intensity, stinger and bed lift are the logic's.
 *  The four stems are one voice (Voices/VoiceGraphs.h): started by one trigger on one clock they stay in phase for
 *  the length of a match, which is why this player has no clock of its own (Audio.md section 6 asked whether Quartz
 *  would hold them; nothing has to). They start together once every stem is loaded or has failed. */
#pragma once

#include "CoreMinimal.h"
#include "Loading/Preload.h"
#include "UObject/GCObject.h"
#include "Voices/VoiceGraphs.h"
#include "client/view/audio.h"

class UAudioComponent;

/** Origin when Now <= Origin, else Origin + ceil((Now - Origin + 0.04) / Grid) * Grid. Pure. */
double CyberlaneNextGridPoint(double Origin, double Now, double Grid);

struct FCyberlaneStemChange {
  /** Seconds of the grid the change starts on; 0 = it starts 0.015 s from now. */
  double Grid = 0.0;
  /** Linear: the new stem to 1, all others to 0. */
  float FadeSeconds = 0.f;
};
/** The table of the sheet's section 5.4, first row that applies: To Base (0, 0.35); From Base (0, 0.70); To Core (0.5, 0.45); Calm to Objective (1.0, 0.85); any other (1.0, 1.35). Pure. */
FCyberlaneStemChange CyberlaneStemChange(cl::view::MusicIntensity From, cl::view::MusicIntensity To);
/** Base "match_base", Calm "match_loop", Objective "match_objective", Core "match_core". */
FName CyberlaneStemOf(cl::view::MusicIntensity Intensity);

class FCyberlaneMusicPlayer : public FGCObject {
public:
  static constexpr double BarSeconds = 2.0;
  static constexpr double StemSeconds = 32.0;
  static constexpr float StingerGain = 0.95f;
  static constexpr float StingerBreathSeconds = 1.35f;

  /** Called once, after Buses.Build and Filters.Build. */
  void Build(UWorld& World);
  /** Follows Music.mode, Music.intensity, Music.stinger and Music.bedLift (sheet, sections 5.1 to 5.8). */
  void Apply(const cl::view::Music& Music, FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, double NowSeconds, float DeltaSeconds);
  cl::view::MusicMode Mode() const;
  /** The intensity whose stem is, or is becoming, the audible one. */
  cl::view::MusicIntensity Intensity() const;
  /** NowSeconds at which the stems started; negative before. */
  double GridOrigin() const;
  /** The gain in force of one stem. */
  float StemGain(cl::view::MusicIntensity Intensity) const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;

private:
  static constexpr int32 NumStems = FCyberlaneVoiceGraphs::NumStems;
  static constexpr int32 NumBeds = 2;
  static constexpr double Unset = -1.0;

  /** A voice whose gains this player moves frame by frame, and lets go of with a fade. */
  struct FLayer {
    TObjectPtr<UAudioComponent> Voice;
    /** In force; the stems use all four, every other layer the first. */
    float Gain[NumStems] = {};
    float Sent[NumStems] = {};
    /** While being let go: the fade's time constant and the seconds until the voice stops. Negative otherwise. */
    float ReleaseSeconds = -1.f;
    float StopIn = -1.f;
    bool bStems = false;

    bool IsReleasing() const { return StopIn >= 0.f; }
    /** Free to start something on: it never played, has ended, or is cut short here because it was only fading. */
    bool Claim();
    void Send();
    void Release(float TimeConstant, float StopAfter);
    void Step(float DeltaSeconds);
  };

  struct FPendingChange {
    double StartSeconds = 0.0;
    float FadeSeconds = 0.f;
    /** The stems' gains when the ramp began; set at its first frame. */
    float From[NumStems] = {};
    bool bRamping = false;
  };

  void SwitchMode(const cl::view::Music& Music, double NowSeconds);
  void StepMenu(FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, float DeltaSeconds);
  void StepStems(const cl::view::Music& Music, FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, double NowSeconds, float DeltaSeconds);
  void StepBeds(const cl::view::Music& Music, FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, float DeltaSeconds);
  void StepStinger(FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, double NowSeconds);
  /** In the menu: asks for the match's stems and beds until all are there, so that a match's music sounds from its loading screen on. */
  void WarmMatch(FCyberlanePreload& Sounds);

  cl::view::MusicMode CurrentMode = cl::view::MusicMode::Silent;
  cl::view::MusicIntensity CurrentIntensity = cl::view::MusicIntensity::Calm;
  double GridOriginSeconds = Unset;
  TOptional<FPendingChange> PendingChange;
  FName PendingStinger;
  double StingerDueSeconds = Unset;
  /** 0 = menu_theme_a, 1 = menu_theme_b: the one this stay in the menu plays, and the one the next entry or end takes. */
  int32 Theme = 0;
  int32 NextTheme = 0;
  /** The theme of this stay sounds (its end takes the next one). */
  bool bThemeSounds = false;
  bool bBedsSound = false;
  /** The match's stems and beds are loaded (or failed). */
  bool bMatchWarm = false;

  FLayer Menu;
  FLayer Stems;
  FLayer Beds[NumBeds];
  FLayer Stinger;
};
