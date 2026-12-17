// The music player: Audio.md section 3.1, audio/sheet.md sections 5.1 to 5.8.
// Browser: A/musicPlayer.ts (modes 54-66, intensity 68-88, end 104-133, menu 135-158, stems and beds 160-227).
#include "Music/MusicPlayer.h"

#include "Components/AudioComponent.h"
#include "CyberlaneAudioLog.h"
#include "Mixer/BusGains.h"

namespace MusicPlayer {
namespace {
using cl::view::MusicIntensity;
using cl::view::MusicMode;

// 5.1: a switch of mode fades what plays with a time constant of a third of 0.35 s; themes stop after 0.35 s, stems
// and beds after 0.40 s, a stinger within 0.05 s.
constexpr float ModeFadeSeconds = 0.35f / 3.f;
constexpr float ThemeStopSeconds = 0.35f;
constexpr float LoopStopSeconds = 0.40f;
constexpr float StingerStopSeconds = 0.05f;
// 5.2: a theme rises linearly from 0.001 to 1 over 0.55 s.
constexpr float ThemeStartGain = 0.001f;
constexpr float ThemeRiseSeconds = 0.55f;
// 5.3, 5.7: time constants of the audible stem's and the beds' rise.
constexpr float StemRiseSeconds = 0.35f;
constexpr float BedRiseSeconds = 0.45f;
// 5.4: a change off the grid starts this far from now.
constexpr double ImmediateSeconds = 0.015;
// 5.8, step 4: the stems fade with a third of 0.22 s and stop after 0.27 s; the beds move to their lift with 0.35 s.
constexpr float EndFadeSeconds = 0.22f / 3.f;
constexpr float EndStopSeconds = 0.27f;
constexpr float BedLiftSeconds = 0.35f;

const FName Themes[] = {TEXT("menu_theme_a"), TEXT("menu_theme_b")};
struct FBed {
  FName Id;
  float Gain;
};
const FBed MatchBeds[] = {{TEXT("district_bluehour_loop"), 0.85f}, {TEXT("district_rain_loop"), 1.f}};

/** When more sources ask than the device plays, the music is the last to go. */
constexpr float EnginePriority = 100.f;
/** A gain that moved less than this since it was last sent is not sent again. */
constexpr float SendStep = 2e-4f;
}  // namespace
}  // namespace MusicPlayer

double CyberlaneNextGridPoint(double Origin, double Now, double Grid) {
  return Now <= Origin ? Origin : Origin + FMath::CeilToDouble((Now - Origin + 0.04) / Grid) * Grid;
}

FCyberlaneStemChange CyberlaneStemChange(cl::view::MusicIntensity From, cl::view::MusicIntensity To) {
  using cl::view::MusicIntensity;
  if (To == MusicIntensity::Base) return {0.0, 0.35f};
  if (From == MusicIntensity::Base) return {0.0, 0.70f};
  if (To == MusicIntensity::Core) return {0.5, 0.45f};
  if (From == MusicIntensity::Calm && To == MusicIntensity::Objective) return {1.0, 0.85f};
  return {1.0, 1.35f};
}

FName CyberlaneStemOf(cl::view::MusicIntensity Intensity) {
  static const FName Ids[] = {TEXT("match_base"), TEXT("match_loop"), TEXT("match_objective"), TEXT("match_core")};
  const int32 Index = static_cast<int32>(Intensity);
  return Index < UE_ARRAY_COUNT(Ids) ? Ids[Index] : NAME_None;
}

bool FCyberlaneMusicPlayer::FLayer::Claim() {
  if (!Voice) return false;
  if (IsReleasing()) {
    Voice->Stop();
    ReleaseSeconds = StopIn = -1.f;
  }
  return !Voice->IsPlaying();
}

void FCyberlaneMusicPlayer::FLayer::Send() {
  for (int32 Index = 0; Index < (bStems ? NumStems : 1); ++Index) {
    if (FMath::Abs(Gain[Index] - Sent[Index]) < MusicPlayer::SendStep && (Gain[Index] == 0.f) == (Sent[Index] == 0.f)) continue;
    Sent[Index] = Gain[Index];
    if (bStems) {
      FCyberlaneVoiceGraphs::SetStemGain(*Voice, Index, Gain[Index]);
    } else {
      FCyberlaneVoiceGraphs::SetGain(*Voice, Gain[Index]);
    }
  }
}

void FCyberlaneMusicPlayer::FLayer::Release(float TimeConstant, float StopAfter) {
  if (!Voice || !Voice->IsPlaying() || IsReleasing()) return;
  ReleaseSeconds = TimeConstant;
  StopIn = StopAfter;
}

void FCyberlaneMusicPlayer::FLayer::Step(float DeltaSeconds) {
  if (!IsReleasing()) return;
  StopIn -= DeltaSeconds;
  if (StopIn <= 0.f) {
    Voice->Stop();
    ReleaseSeconds = StopIn = -1.f;
    return;
  }
  for (float& Value : Gain) Value = CyberlaneApproach(Value, 0.f, DeltaSeconds, ReleaseSeconds);
  Send();
}

void FCyberlaneMusicPlayer::Build(UWorld& World) {
  if (Menu.Voice) return;
  for (FLayer* Layer : {&Menu, &Stems, &Beds[0], &Beds[1], &Stinger}) Layer->Voice = FCyberlaneVoiceGraphs::MakeVoice(World);
  Stems.bStems = true;
}

void FCyberlaneMusicPlayer::SwitchMode(const cl::view::Music& Music, double NowSeconds) {
  using namespace MusicPlayer;
  const bool bMatchEnds = CurrentMode == MusicMode::Match && Music.mode == MusicMode::MatchEnd;
  PendingChange.Reset();
  PendingStinger = NAME_None;
  StingerDueSeconds = Unset;
  if (Stinger.Voice->IsPlaying()) Stinger.Voice->FadeOut(StingerStopSeconds, 0.f);
  Menu.Release(ModeFadeSeconds, ThemeStopSeconds);
  bThemeSounds = false;
  if (bMatchEnds) {
    // 5.8, step 4: the stems go, the beds stay and lift.
    Stems.Release(EndFadeSeconds, EndStopSeconds);
  } else {
    Stems.Release(ModeFadeSeconds, LoopStopSeconds);
    for (FLayer& Bed : Beds) Bed.Release(ModeFadeSeconds, LoopStopSeconds);
    bBedsSound = false;
  }
  GridOriginSeconds = Unset;
  UE_LOG(LogCyberlaneAudio, Verbose, TEXT("music mode %d -> %d at %.2f"), static_cast<int32>(CurrentMode), static_cast<int32>(Music.mode), NowSeconds);
  CurrentMode = Music.mode;
  if (CurrentMode == MusicMode::Match) CurrentIntensity = MusicIntensity::Calm;
  if (CurrentMode == MusicMode::Menu) {
    // Each entry into the menu takes the next theme, a first.
    Theme = NextTheme;
    NextTheme = 1 - NextTheme;
  }
  if (CurrentMode == MusicMode::MatchEnd) {
    PendingStinger = CyberlaneSoundName(Music.stinger);
    StingerDueSeconds = NowSeconds + StingerBreathSeconds;
  }
}

void FCyberlaneMusicPlayer::StepMenu(FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, float DeltaSeconds) {
  using namespace MusicPlayer;
  if (bThemeSounds && !Menu.Voice->IsPlaying()) {
    // A theme is not looped: its end takes the other one.
    bThemeSounds = false;
    Theme = NextTheme;
    NextTheme = 1 - NextTheme;
  }
  if (!bThemeSounds) {
    USoundWave* Wave = Sounds.Find(Themes[Theme]);
    if (!Wave || !Menu.Claim()) return;
    FCyberlaneVoiceStart Start;
    Start.Wave = Wave;
    Start.Bus = ECyberlaneBus::Music;
    Start.Gain = ThemeStartGain;
    Start.Priority = EnginePriority;
    bThemeSounds = Graphs.Start(*Menu.Voice, Start);
    UE_LOG(LogCyberlaneAudio, Verbose, TEXT("music theme %s starts"), *Themes[Theme].ToString());
    Menu.Gain[0] = Menu.Sent[0] = ThemeStartGain;
    return;
  }
  Menu.Gain[0] = FMath::Min(1.f, Menu.Gain[0] + DeltaSeconds * (1.f - ThemeStartGain) / ThemeRiseSeconds);
  Menu.Send();
}

void FCyberlaneMusicPlayer::StepStems(const cl::view::Music& Music, FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, double NowSeconds, float DeltaSeconds) {
  using namespace MusicPlayer;
  if (GridOriginSeconds == Unset) {
    // Asked every frame until each stem is there or has failed (the calm stem is loaded by this asking).
    USoundWave* Waves[NumStems];
    bool bSettled = true, bAny = false;
    for (int32 Stem = 0; Stem < NumStems; ++Stem) {
      const FName Id = CyberlaneStemOf(static_cast<MusicIntensity>(Stem));
      Waves[Stem] = Sounds.Find(Id);
      bSettled &= Sounds.IsSettled(Id);
      bAny |= Waves[Stem] != nullptr;
    }
    CurrentIntensity = Music.intensity;
    if (!bSettled || !bAny || !Stems.Claim()) return;
    for (int32 Stem = 0; Stem < NumStems; ++Stem) Stems.Gain[Stem] = Stems.Sent[Stem] = 0.f;
    if (!Graphs.StartStems(*Stems.Voice, Waves, Stems.Sent)) return;
    GridOriginSeconds = NowSeconds;
    UE_LOG(LogCyberlaneAudio, Verbose, TEXT("music stems start at %.2f, intensity %d"), NowSeconds, static_cast<int32>(CurrentIntensity));
    return;
  }

  if (Music.intensity != CurrentIntensity) {
    // Until its start every stem holds the gain it has; a newer change replaces one that waits or runs.
    const FCyberlaneStemChange Change = CyberlaneStemChange(CurrentIntensity, Music.intensity);
    FPendingChange Pending;
    Pending.StartSeconds = Change.Grid > 0.0 ? CyberlaneNextGridPoint(GridOriginSeconds, NowSeconds, Change.Grid) : NowSeconds + ImmediateSeconds;
    Pending.FadeSeconds = Change.FadeSeconds;
    PendingChange = Pending;
    UE_LOG(LogCyberlaneAudio, Verbose, TEXT("music intensity %d -> %d at %.2f: from %.2f over %.2f s"), static_cast<int32>(CurrentIntensity),
           static_cast<int32>(Music.intensity), NowSeconds, Pending.StartSeconds, Pending.FadeSeconds);
    CurrentIntensity = Music.intensity;
  }

  const int32 Audible = static_cast<int32>(CurrentIntensity);
  if (!PendingChange) {
    // The stem that starts audible rises with 0.35 s; afterwards this holds the gains where the last change left them.
    for (int32 Stem = 0; Stem < NumStems; ++Stem) {
      const float Target = Stem == Audible ? 1.f : 0.f;
      const float Gain = CyberlaneApproach(Stems.Gain[Stem], Target, DeltaSeconds, StemRiseSeconds);
      // An exponential rise never arrives: the last ten-thousandth is taken in one step.
      Stems.Gain[Stem] = FMath::IsNearlyEqual(Gain, Target, 1e-4f) ? Target : Gain;
    }
  } else if (NowSeconds >= PendingChange->StartSeconds) {
    if (!PendingChange->bRamping) {
      PendingChange->bRamping = true;
      FMemory::Memcpy(PendingChange->From, Stems.Gain, sizeof(PendingChange->From));
    }
    const float Along = FMath::Clamp(static_cast<float>((NowSeconds - PendingChange->StartSeconds) / PendingChange->FadeSeconds), 0.f, 1.f);
    for (int32 Stem = 0; Stem < NumStems; ++Stem) {
      Stems.Gain[Stem] = FMath::Lerp(PendingChange->From[Stem], Stem == Audible ? 1.f : 0.f, Along);
    }
    if (Along >= 1.f) PendingChange.Reset();
  }
  Stems.Send();
}

void FCyberlaneMusicPlayer::StepBeds(const cl::view::Music& Music, FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, float DeltaSeconds) {
  using namespace MusicPlayer;
  const bool bEnd = CurrentMode == MusicMode::MatchEnd;
  if (!bBedsSound) {
    // Both start together, with the match's music; none starts once the match is decided.
    USoundWave* Waves[NumBeds] = {Sounds.Find(MatchBeds[0].Id), Sounds.Find(MatchBeds[1].Id)};
    if (bEnd || !Waves[0] || !Waves[1] || !Beds[0].Claim() || !Beds[1].Claim()) return;
    for (int32 Bed = 0; Bed < NumBeds; ++Bed) {
      FCyberlaneVoiceStart Start;
      Start.Wave = Waves[Bed];
      Start.Bus = ECyberlaneBus::Bed;
      Start.Gain = 0.f;
      Start.bLoop = true;
      Start.Priority = EnginePriority;
      Graphs.Start(*Beds[Bed].Voice, Start);
      Beds[Bed].Gain[0] = Beds[Bed].Sent[0] = 0.f;
    }
    bBedsSound = true;
    return;
  }
  for (int32 Bed = 0; Bed < NumBeds; ++Bed) {
    const float Target = MatchBeds[Bed].Gain * (bEnd ? Music.bedLift : 1.f);
    Beds[Bed].Gain[0] = CyberlaneApproach(Beds[Bed].Gain[0], Target, DeltaSeconds, bEnd ? BedLiftSeconds : BedRiseSeconds);
    Beds[Bed].Send();
  }
}

void FCyberlaneMusicPlayer::StepStinger(FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, double NowSeconds) {
  if (PendingStinger.IsNone()) return;
  USoundWave* Wave = Sounds.Find(PendingStinger);
  if (!Wave && Sounds.IsSettled(PendingStinger)) {
    UE_LOG(LogCyberlaneAudio, Warning, TEXT("The end's stinger %s cannot be played"), *PendingStinger.ToString());
    PendingStinger = NAME_None;
    return;
  }
  if (!Wave || NowSeconds < StingerDueSeconds || !Stinger.Claim()) return;
  FCyberlaneVoiceStart Start;
  Start.Wave = Wave;
  Start.Bus = ECyberlaneBus::Music;
  Start.Gain = StingerGain;
  Start.Priority = MusicPlayer::EnginePriority;
  Graphs.Start(*Stinger.Voice, Start);
  UE_LOG(LogCyberlaneAudio, Verbose, TEXT("music stinger %s at %.2f"), *PendingStinger.ToString(), NowSeconds);
  PendingStinger = NAME_None;
}

void FCyberlaneMusicPlayer::WarmMatch(FCyberlanePreload& Sounds) {
  // The browser fetched a stem when the match asked for it, on a page that did nothing else. Here the loading screen
  // builds the world on the game thread for seconds and asynchronous loads wait with it: asked for only then, the
  // stems sounded twelve seconds into the loading screen. The menu has time to spare.
  if (bMatchWarm) return;
  bool bAll = true;
  for (int32 Stem = 0; Stem < NumStems; ++Stem) {
    const FName Id = CyberlaneStemOf(static_cast<cl::view::MusicIntensity>(Stem));
    Sounds.Find(Id);
    bAll &= Sounds.IsSettled(Id);
  }
  for (const MusicPlayer::FBed& Bed : MusicPlayer::MatchBeds) {
    Sounds.Find(Bed.Id);
    bAll &= Sounds.IsSettled(Bed.Id);
  }
  if (bAll) UE_LOG(LogCyberlaneAudio, Verbose, TEXT("music of the match loaded in the menu"));
  bMatchWarm = bAll;
}

void FCyberlaneMusicPlayer::Apply(const cl::view::Music& Music, FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, double NowSeconds, float DeltaSeconds) {
  using cl::view::MusicMode;
  if (!Menu.Voice) return;
  if (CurrentMode != Music.mode) SwitchMode(Music, NowSeconds);
  for (FLayer* Layer : {&Menu, &Stems, &Beds[0], &Beds[1]}) Layer->Step(DeltaSeconds);

  if (CurrentMode == MusicMode::Menu) {
    StepMenu(Sounds, Graphs, DeltaSeconds);
    WarmMatch(Sounds);
  }
  if (CurrentMode == MusicMode::Match) StepStems(Music, Sounds, Graphs, NowSeconds, DeltaSeconds);
  if (CurrentMode == MusicMode::Match || CurrentMode == MusicMode::MatchEnd) StepBeds(Music, Sounds, Graphs, DeltaSeconds);
  StepStinger(Sounds, Graphs, NowSeconds);
}

cl::view::MusicMode FCyberlaneMusicPlayer::Mode() const {
  return CurrentMode;
}

cl::view::MusicIntensity FCyberlaneMusicPlayer::Intensity() const {
  return CurrentIntensity;
}

double FCyberlaneMusicPlayer::GridOrigin() const {
  return GridOriginSeconds;
}

float FCyberlaneMusicPlayer::StemGain(cl::view::MusicIntensity Intensity) const {
  return Stems.Gain[static_cast<int32>(Intensity)];
}

void FCyberlaneMusicPlayer::AddReferencedObjects(FReferenceCollector& Collector) {
  for (FLayer* Layer : {&Menu, &Stems, &Beds[0], &Beds[1], &Stinger}) Collector.AddReferencedObject(Layer->Voice);
}

FString FCyberlaneMusicPlayer::GetReferencerName() const {
  return TEXT("FCyberlaneMusicPlayer");
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace MusicPlayer {
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneMusicGridTest, "Cyberlane.Audio.MusicGrid", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyberlaneMusicGridTest::RunTest(const FString&) {
  // Sheet 5.4: the next grid point, and a point less than 40 ms ahead is skipped.
  TestEqual(TEXT("before the origin"), CyberlaneNextGridPoint(10.0, 9.0, 1.0), 10.0);
  TestEqual(TEXT("the next half bar"), CyberlaneNextGridPoint(10.0, 10.3, 1.0), 11.0);
  TestEqual(TEXT("30 ms ahead is skipped"), CyberlaneNextGridPoint(10.0, 10.97, 1.0), 12.0);
  TestEqual(TEXT("50 ms ahead is taken"), CyberlaneNextGridPoint(10.0, 10.95, 1.0), 11.0);
  TestEqual(TEXT("the next quarter bar"), CyberlaneNextGridPoint(10.0, 10.6, 0.5), 11.0);
  const auto Row = [this](MusicIntensity From, MusicIntensity To, double Grid, float Fade) {
    const FCyberlaneStemChange Change = CyberlaneStemChange(From, To);
    TestEqual(TEXT("grid"), Change.Grid, Grid);
    TestEqual(TEXT("fade"), Change.FadeSeconds, Fade);
  };
  Row(MusicIntensity::Core, MusicIntensity::Base, 0.0, 0.35f);
  Row(MusicIntensity::Base, MusicIntensity::Core, 0.0, 0.70f);
  Row(MusicIntensity::Calm, MusicIntensity::Core, 0.5, 0.45f);
  Row(MusicIntensity::Calm, MusicIntensity::Objective, 1.0, 0.85f);
  Row(MusicIntensity::Objective, MusicIntensity::Calm, 1.0, 1.35f);
  Row(MusicIntensity::Core, MusicIntensity::Objective, 1.0, 1.35f);
  TestEqual(TEXT("the calm stem"), CyberlaneStemOf(MusicIntensity::Calm), FName(TEXT("match_loop")));
  return true;
}
}  // namespace MusicPlayer
#endif
