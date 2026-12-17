# CyberlaneAudio: sound, music, voices, announcer

Conventions: `README.md` of this directory. Reference: `A/` = `packages/client/src/audio/`. This file is
the module's frame; every table (mix presets, ducking, sound catalogue, announcer events, cooldowns) is in
`audio/sheet.md`.

## 1. What the module is, and where the line runs
The browser's audio code is two things. **What is to be heard and how loud** is decision: which sound an event
starts, with which gain, on which bus, whether it may steal a voice, what ducks under what, which line the
announcer says next, which music stem plays. That is 3,100 lines of tuned tables and rules (`soundMap.ts`,
`mixModel.ts`, `pool.ts`, `announcerModel.ts`, `speechChannel.ts`, `voiceDirector.ts`, `musicDirector.ts`,
`matchBridge.ts`, `cuesModel.ts`, `matchEnd.ts`, `relayContest.ts`, `settingsModel.ts`), and it is translated
into `native/client/audio/`. It reaches this module as `cl::view::Audio`
(`native/client/view/audio.h`): sounds to start, loops alive, lines to say, music mode and intensity, bus gains.

**Making the sound** is this module: files, voices, buses, filters, the limiter, the music's clock. The browser
built that from Web Audio nodes (`engine.ts` 864 lines, `musicPlayer.ts` 271, `bank.ts` 112); here it is Unreal's
audio engine, and nothing of the node graph is copied as code: submixes carry the buses, submix effects the limiter
and the filters, Quartz the bar clock.

**Fixed**: every number of `audio/sheet.md`: gains, presets, ducking amounts and
times, filter frequencies, the voice pool's rules, spatialisation, music timing, announcer and voice rules, the
catalogue. **Free:** reverb and occlusion from the world (none existed), true stereo width of positional sounds,
a better limiter; none of them may change a level the sheet states by more than 1 dB at the listener.

## 2. Import (text only): `Build/import_audio.py`
- Sources under `art/audio/`: `sfx/<group>/<id>.ogg` (163 files in the seven groups `lane`, `combat`,
  `structures`, `jungle`, `programs`, `ui`, `ambience`), `music/<id>.ogg` (6),
  `voices/<figure>/<figure>_<occasion>.mp3` (the ten figures, 37 files), `announcer/<voice>/<file>.mp3` (the six
  voices `robot_system`, `stadium`, `anchor`, `system`, `robot_arena`, `robot_mascot`, 57 files each). Not imported:
  everything in `previous/`, `raw/`, `round1/`, `designs/`, `dialogues/`, every `*_sample.mp3` and `*_dry.mp3`, and
  the files directly in `sfx/`, `voices/` and `announcer/`.
- MP3 files are decoded to WAV by the script (ffmpeg) before the import; OGG is imported as it is.
- **Content path.** A file's asset is `/Game/Audio/` + its path below `art/audio/` without the extension, in the
  directories' own lower case: `art/audio/sfx/lane/drone_melee_attack.ogg` is
  `/Game/Audio/sfx/lane/drone_melee_attack`, `art/audio/announcer/stadium/victory.mp3` is
  `/Game/Audio/announcer/stadium/victory`. The asset's name is the file's name.
- **Sound id.** The key the view names a sound by: for `sfx/` and `music/` the file's name (`Sound::id`,
  `Loop::id`, `Music::stinger`; the names are unique across the seven groups and the music), for `voices/` and
  `announcer/` the path below `art/audio/` without the extension (`Line::id`: `announcer/stadium/victory`,
  `voices/afk/afk_kill`).
- The script writes `Content/Audio/catalogue.json`: `{ "sounds": [ { "id", "path", "seconds", "peak",
  "leadSilence" } ] }`, one entry per imported file, sorted by id: `id` the sound id, `path` the content path,
  `seconds` the length, `peak` the largest absolute sample (0..1), `leadSilence` the seconds before the first sample
  at or above 4.5 % of the peak, searched in 2 ms steps within the first 0.35 s (0 if the peak is below 0.0001 or
  nothing is found; sheet, section 7). It fails when a sound id of the logic's catalogue has no file.

## 3. Files
`Public/`: `CyberlaneAudioSubsystem.h` (exists, grows: beside `void ApplyFrame(const cl::view::Frame& Frame)` it
declares `void SetListener(const FVector2D& FocusMetres, float Zoom, float Width = 1.f)` for the camera's focus on
the ground in map metres, its distance divided by 24 and the view's aspect divided by 16/9 (at least 1), `void SetSend(TFunction<void(const cl::view::Intent&)> Send)` for the way
back to the client, `void PreloadProgress(int32& OutDone, int32& OutTotal) const` for the loading screen's sound
counts, the overrides `virtual void Deinitialize() override` and
`virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override` which is true for Game and PIE,
and the private member `struct FCyberlaneAudioParts* Parts = nullptr` whose type `Private/CyberlaneAudioSubsystem.cpp`
defines; it includes `client/view/intents.h` as well; CyberlaneGame calls `SetSend` once and `SetListener` before
every `ApplyFrame`), `CyberlaneSoundSetRegistry.h` (exists, grows: it keeps `CoreMinimal.h` for `FString` and `FName`
and its registry lines, puts `ECyberlaneBus` before the entry and gives the entry two more members:
`enum class ECyberlaneBus : uint8 { Protected, Sfx, Bed, Music, Announcer, Voice, OwnCast, Incoming, Crowd, Ambient };`
`struct FCyberlaneSoundSetEntry { FString Path; ECyberlaneBus DefaultBus = ECyberlaneBus::Sfx; bool bPreloadWithMatch = true; };`
the first six values equal `cl::view::Bus` number for number, the last four are `cl::view::SubBus` plus 5; `Path` is
the set's content directory without a slash at its end; `DefaultBus` is the bus of a sound of the set when the view
names none, which is the case for lines, music, beds and stingers; `bPreloadWithMatch` true means every match loads
the set, false means a match loads it only when it is the chosen announcer voice or a figure of the roster).

| File | Purpose | Reference |
|---|---|---|
| `Private/Mixer/Buses.{h,cpp}` | declares `FCyberlaneBuses`, `CyberlaneBusOf`, `CyberlaneBusParent`, `CyberlaneBusName` (section 3.1): the ten buses of `ECyberlaneBus` as submixes built in code at start: protected (with the sub-buses own-cast and incoming), sfx (with the sub-buses crowd and ambient), bed, music, announcer, voice, then the sum with the master gain and mono, then the output with the ceiling of −1.2 dB | `A/engine.ts:150-232` |
| `Private/Mixer/BusGains.{h,cpp}` | declares `FCyberlaneBusGains`, `CyberlaneApproach`, `CyberlaneDbToGain`, `CyberlaneBusTimeConstant`, `CyberlaneSubBusGain`, `CyberlaneSubBusTimeConstant` (section 3.1): moves each bus to `view::Audio::busGain` (0.018 s when `busFast`, else 0.11 s), the master to `view::Audio::master` (0.025 s), the four sub-buses to `view::Audio::subBusDb` | `A/engine.ts:255-271`, `A/mixModel.ts:167-202` |
| `Private/Mixer/Limiter.{h,cpp}` | declares `FCyberlaneLimiter` (section 3.1): the limiter on the output (knee 6 dB, attack 2 ms, release 120 ms; threshold and ratio from `view::Audio::limiterThresholdDb` and `limiterRatio`, moved with 0.05 s) | `A/engine.ts:162-168, 259-260`, `A/mixModel.ts:53-102` |
| `Private/Mixer/Filters.{h,cpp}` | declares `FCyberlaneFilters`, `CyberlaneMusicLowpassTimeConstant`, `CyberlaneBassCarveTimeConstant`, `CyberlaneSetTilt` (section 3.1): the fixed filters of crowd and ambient, the per-voice tilt shelf at 2.4 kHz, the stems' submix with the low-pass (`view::Music::lowpassHz`) and the bass carve at 85 Hz (`view::Music::bassCarveDb`) | `A/engine.ts:189-225, 415-420`, `A/musicPlayer.ts:90-102, 160-172` |
| `Private/Voices/VoicePool.{h,cpp}` | declares `FCyberlaneVoicePool` (section 3.1): 24 playing voices and 8 spare ones for fading voices as pooled audio components; starts what `view::Audio::sounds` lists (the logic already decided admission and stealing: the voice named by `Sound::steals` fades over 25 ms) and names what it could not start and every voice that has ended (the logic's pool holds a voice until then: it knows no file's length) | `A/pool.ts`, `A/engine.ts:378-444` |
| `Private/Voices/Spatial.{h,cpp}` | declares `FCyberlaneListener`, `FCyberlaneSpatial`, `CyberlaneSpatialize`, `namespace CyberlaneSpatialNumbers` (section 3.1): pan and gain of a positional sound from listener, position, zoom factor and view width by the sheet's formula (full within 11 m, silent beyond 32 m, pan ± 0.85); a pure function without a world; Unreal's attenuation curves are unused | `A/mixModel.ts:209-240` |
| `Private/Voices/Loops.{h,cpp}` | declares `FCyberlaneLoops` (section 3.1): loops by `Loop::key`: started silent, moved, re-pitched and faded out with `view::Audio::loops` | `A/engine.ts:446-489`, `A/matchBridge.ts:575-611` |
| `Private/Speech/SpeechPlayer.{h,cpp}` | declares `FCyberlaneSpeechPlayer` (section 3.1): announcer and figure lines one at a time from `view::Audio::lines`; reports a line's start (with length and leading silence) and its end to the client (the logic queues by them) | `A/speechChannel.ts`, `A/engine.ts:553-701, 717-741, 782-840` |
| `Private/Music/MusicPlayer.{h,cpp}` | declares `FCyberlaneMusicPlayer`, `CyberlaneNextGridPoint`, `FCyberlaneStemChange`, `CyberlaneStemChange`, `CyberlaneStemOf` (section 3.1): menu themes, the four match stems in phase on a Quartz clock (bar 2.0 s), intensity changes on the grid with the sheet's crossfades, beds, the match-end sequence and stingers, all from `view::Music` | `A/musicPlayer.ts`, `A/musicDirector.ts:77-82` |
| `Private/Sets/<Name>.cpp` | one per sound set: `Sfx<Group>` × 7, `Music`, `Announcer<Voice>` × 6, `Voice<Figure>` × 10; registers the set's id, content path, default bus and when it loads (sheet, section 9.1: the set's row names all four) | `A/bank.ts`, `A/matchBridge.ts:229` (tiers) |
| `Private/Loading/Preload.{h,cpp}` | declares `FCyberlanePreload`, `FCyberlaneSoundInfo`, `FCyberlaneMatchSounds`, `CyberlanePreloadTier`, `CyberlaneSoundName` (section 3.1): reads `Content/Audio/catalogue.json`, finds a sound by its id, loads a match's sounds in the three tiers and counts them for the loading screen | `A/bank.ts`, `A/matchBridge.ts:46-142, 207-234` |
| `Private/CyberlaneAudioSubsystem.cpp` (exists, grows) | defines `FCyberlaneAudioParts` and the frame of section 3.2: listener, bus gains, limiter, filters, preload, sounds, loops, lines, music | |

A header beside every body: the subsystem's file includes all ten, and `Spatial`, `BusGains`, `Filters`,
`MusicPlayer` and `Preload` carry pure functions a test calls without a world.

### 3.1 Declarations of the Private headers
Every header starts with `#pragma once`, includes `CoreMinimal.h`, `client/view/audio.h` and what its declarations
name, and declares exactly what its block lists; private members are the body's own choice. Classes that hold
`UObject`s derive from `FGCObject` (`UObject/GCObject.h`) and keep them alive through `AddReferencedObjects`. Who
calls: `Private/CyberlaneAudioSubsystem.cpp`, once per frame, in the order of section 3.2, unless a line says
otherwise. `DeltaSeconds` is `Frame::delta`; `NowSeconds` is the module's clock, the sum of every `Frame::delta`
since the subsystem began. A "time constant" is the sheet's exponential approach, `CyberlaneApproach`.

`Private/Mixer/Buses.h` (includes `CyberlaneSoundSetRegistry.h`):
```cpp
class USoundSubmix;
inline constexpr int32 CyberlaneBusNum = 10;

/** Where a sound of the view goes: OwnCast or Incoming only with Bus::Protected, Crowd or Ambient only with Bus::Sfx; every other pair is the bus itself. */
ECyberlaneBus CyberlaneBusOf(cl::view::Bus Bus, cl::view::SubBus SubBus);
/** Protected for OwnCast and Incoming, Sfx for Crowd and Ambient, the bus itself for the six others. */
ECyberlaneBus CyberlaneBusParent(ECyberlaneBus Bus);
/** "Protected", "Sfx", "Bed", "Music", "Announcer", "Voice", "OwnCast", "Incoming", "Crowd", "Ambient". */
const TCHAR* CyberlaneBusName(ECyberlaneBus Bus);

class FCyberlaneBuses : public FGCObject {
public:
  static constexpr float CeilingDb = -1.2f;
  /** Makes the twelve submixes (ten buses, the sum, the output) for this world's audio device. Called once, at the first frame. */
  void Build(UWorld& World);
  bool IsBuilt() const;
  /** The submix a source of this bus is sent to. */
  USoundSubmix* Submix(ECyberlaneBus Bus) const;
  /** The six buses meet here; its volume is the master gain. */
  USoundSubmix* Sum() const;
  /** After the sum: the limiter's place (Limiter.cpp adds the effect), then the fixed ceiling, then the device. */
  USoundSubmix* Output() const;
  /** Sets the output volume of a bus's submix now (linear). */
  void SetGain(ECyberlaneBus Bus, float Linear);
  void SetMasterGain(float Linear);
  /** Mono: both output channels carry (left + right) / 2 of the sum. */
  void SetMono(bool bMono);
  bool IsMono() const;
  /** The parent submix of a bus as built: Sum() for the six, the parent bus's submix for the four sub-buses. */
  USoundSubmix* ParentOf(ECyberlaneBus Bus) const;
  /** The output's volume as built: 10^(CeilingDb / 20) = 0.871. */
  float CeilingGain() const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;
};
```
Chain (sheet 2.1): source → its bus's submix → (a sub-bus: its parent) → `Sum()` (master gain, mono) → `Output()`
(limiter, then volume 0.871) → the audio device. Every submix starts at volume 1. The test `Cyberlane.Audio.Buses`
is written at the foot of `Buses.cpp` inside `#if WITH_DEV_AUTOMATION_TESTS`: after `Build`, `Submix` is non-null
for all ten values, `ParentOf` is `Sum()` for the six buses, `Submix(Protected)` for OwnCast and Incoming,
`Submix(Sfx)` for Crowd and Ambient, `CeilingGain()` is 0.871 ± 0.001, and `CyberlaneBusOf` returns for
(Protected, Incoming) Incoming, (Protected, OwnCast) OwnCast, (Sfx, Crowd) Crowd, (Sfx, Ambient) Ambient, (Sfx,
OwnCast) Sfx, (Protected, Crowd) Protected, (Bed, Ambient) Bed.

`Private/Mixer/BusGains.h` (includes `Mixer/Buses.h`):
```cpp
/** One step of an exponential approach: Current + (Target - Current) * (1 - exp(-DeltaSeconds / TimeConstant)); Target when TimeConstant <= 0. */
float CyberlaneApproach(float Current, float Target, float DeltaSeconds, float TimeConstant);
/** 10^(Db / 20). */
float CyberlaneDbToGain(float Db);
/** 0.018 when bFast, else 0.11. */
float CyberlaneBusTimeConstant(bool bFast);
/** The linear gain of a sub-bus below its bus from view::Audio::subBusDb: 10^(-|SubBusDb| / 20); a sub-bus is never above its bus. */
float CyberlaneSubBusGain(float SubBusDb);
/** OwnCast: 0.012 when TargetGain < CurrentGain, else 0.065. Incoming: 0.012 when TargetGain < 0.99, else 0.09. Crowd, Ambient: 0.14. None: 0. */
float CyberlaneSubBusTimeConstant(cl::view::SubBus SubBus, float CurrentGain, float TargetGain);

class FCyberlaneBusGains {
public:
  static constexpr float MasterSeconds = 0.025f;
  /** Moves the master, the six buses (Audio.busGain[i] with Audio.busFast[i], i = cl::view::Bus) and the four sub-buses (Audio.subBusDb[i], i = SubBus - 1), sets them on Buses and passes Audio.mono to Buses.SetMono. The first call sets every gain to its target at once. */
  void Apply(const cl::view::Audio& Audio, float DeltaSeconds, FCyberlaneBuses& Buses);
  /** The gain in force (linear); for a sub-bus its gain below its bus. */
  float Gain(ECyberlaneBus Bus) const;
  float Master() const;
};
```

`Private/Mixer/Limiter.h` (includes `Mixer/Buses.h`):
```cpp
class FCyberlaneLimiter : public FGCObject {
public:
  static constexpr float KneeDb = 6.f;
  static constexpr float AttackSeconds = 0.002f;
  static constexpr float ReleaseSeconds = 0.12f;
  static constexpr float MoveSeconds = 0.05f;
  /** Puts one compressor on Buses.Output(), before its volume, with threshold -6 dB and ratio 12. Called once, after Buses.Build. */
  void Build(FCyberlaneBuses& Buses);
  /** Moves threshold and ratio towards Audio.limiterThresholdDb and Audio.limiterRatio with MoveSeconds; the first call sets them at once. */
  void Apply(const cl::view::Audio& Audio, float DeltaSeconds);
  float ThresholdDb() const;
  float Ratio() const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;
};
```

`Private/Mixer/Filters.h` (includes `Mixer/Buses.h`):
```cpp
class UAudioComponent;

/** By the target cutoff: 0.16 at or below 680 Hz, 0.20 up to 2400 Hz, 0.022 up to 3600 Hz, 0.28 above. */
float CyberlaneMusicLowpassTimeConstant(float TargetHz);
/** 0.022 when TargetDb is below -0.05, else 0.14. */
float CyberlaneBassCarveTimeConstant(float TargetDb);
/** A high shelf at 2400 Hz with TiltDb on this voice before its gain; nothing when |TiltDb| <= 0.05. Called by VoicePool.cpp before a voice starts. */
void CyberlaneSetTilt(UAudioComponent& Voice, float TiltDb);

class FCyberlaneFilters : public FGCObject {
public:
  static constexpr float TiltHz = 2400.f;
  static constexpr float LowpassQ = 0.707f;
  static constexpr float CarveHz = 85.f;
  static constexpr float CarveQ = 1.1f;
  /** Crowd: high-pass 190 Hz, then high shelf 2200 Hz at -5.5 dB. Ambient: high-pass 260 Hz, then low-pass 3400 Hz. Makes the stems' submix below Buses.Submix(Music) with a low-pass (18000 Hz, Q 0.707) and a peaking filter (85 Hz, Q 1.1, 0 dB). Called once, after Buses.Build. */
  void Build(FCyberlaneBuses& Buses);
  /** Moves the low-pass towards Music.lowpassHz and the carve towards Music.bassCarveDb with the two time constants above; the first call sets them at once. */
  void Apply(const cl::view::Music& Music, float DeltaSeconds);
  /** Where MusicPlayer.cpp sends the four stems (menu themes and stingers go to the music bus itself). */
  USoundSubmix* StemSubmix() const;
  float LowpassHz() const;
  float BassCarveDb() const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;
};
```

`Private/Voices/Spatial.h` (includes nothing of Unreal's audio):
```cpp
namespace CyberlaneSpatialNumbers {
inline constexpr float NearMetres = 11.f;
inline constexpr float FarMetres = 32.f;
inline constexpr float FallPower = 1.6f;
inline constexpr float MaxPan = 0.85f;
inline constexpr float PanMetres = 13.5f;
inline constexpr float DepthScale = 1.2f;
inline constexpr float ZoomMin = 0.65f;
inline constexpr float ZoomMax = 1.65f;
}

/** Where the viewer listens: the camera's focus on the ground in map metres (x east, y south), camera distance / 24, and the view's aspect / (16/9), at least 1. */
struct FCyberlaneListener {
  FVector2D Focus = FVector2D::ZeroVector;
  float Zoom = 1.f;
  float Width = 1.f;
};

struct FCyberlaneSpatial {
  float Gain = 1.f;
  float Pan = 0.f;   // -1 left .. 1 right
};

/** The sheet's formula (section 4), nothing else: z = clamp(Zoom, 0.65, 1.65); w = clamp(Width, 1, 3); dx = (Position.X - Focus.X) / z / w; dy = (Position.Y - Focus.Y) * 1.2 / z; d = hypot(dx, dy); Gain = 1 for d <= 11, 0 for d >= 32, else (1 - (d - 11) / 21)^1.6; Pan = 0 when bMono, else clamp(dx / 13.5 * 0.85, -0.85, 0.85). */
FCyberlaneSpatial CyberlaneSpatialize(const FCyberlaneListener& Listener, const FVector2D& Position, bool bMono);
```
Callers: `VoicePool.cpp`, `Loops.cpp`, `SpeechPlayer.cpp` for every positional request (a request without a
position has gain 1 and pan 0 and does not call it), and the test `Cyberlane.Audio.Spatial`, written at the foot of
`Spatial.cpp` inside `#if WITH_DEV_AUTOMATION_TESTS` against the table of the sheet's section 4.

`Private/Loading/Preload.h` (includes `CyberlaneSoundSetRegistry.h`, `client/view/frame.h`):
```cpp
class USoundWave;

/** One entry of Content/Audio/catalogue.json. */
struct FCyberlaneSoundInfo {
  FSoftObjectPath Asset;      // "path" + "." + the asset's name
  FName Set;                  // id of the registered set whose Path is "path" without its last segment; NAME_None if no set has it
  ECyberlaneBus DefaultBus = ECyberlaneBus::Sfx;   // the set's
  float Seconds = 0.f;
  float LeadSilence = 0.f;
};

/** What a match needs beyond the sets every match loads. */
struct FCyberlaneMatchSounds {
  FName OwnFigure;            // "afk"; NAME_None while unknown
  TArray<FName> Figures;      // every figure of the roster, the own one included
  FName AnnouncerVoice;       // "robot_system"
  bool operator==(const FCyberlaneMatchSounds& Other) const;
};

/** The view's id as a name: the same characters. */
FName CyberlaneSoundName(cl::view::Text Id);
/** The tier of the sheet's section 10: 1, 2 or 3; 0 for a sound no match's tier loads. Pure. */
int32 CyberlanePreloadTier(FName Id, FName Set, const FCyberlaneMatchSounds& Match);

class FCyberlanePreload : public FGCObject {
public:
  /** Reads Content/Audio/catalogue.json and the SoundSet registry. Called once, at the first frame. A missing file is logged once and leaves the catalogue empty. */
  void Build();
  /** Reads the match's needs from the frame and loads tier after tier, each tier's sounds all at once (asynchronously). A changed roster or voice starts the tiers again for what is not loaded yet. */
  void Apply(const cl::view::Frame& Frame);
  /** The loaded sound, or nullptr. Asking for a known id that is not loaded starts its loading; an unknown id is logged once. */
  USoundWave* Find(FName Id);
  /** The catalogue's entry, or nullptr for an unknown id. */
  const FCyberlaneSoundInfo* Info(FName Id) const;
  bool IsLoaded(FName Id) const;
  /** Sounds of the three tiers of the match in force, and how many of them are loaded or have failed. Both 0 without a match. */
  int32 NumTotal() const;
  int32 NumDone() const;
  /** The tier being loaded: 1..3, 4 when all three are done, 0 without a match. */
  int32 Tier() const;
  const FCyberlaneMatchSounds& Match() const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;
};
```
`Apply` reads: a match is in force while `Frame::players` is not empty; `Figures` are the `Player::figure` of all
players, `OwnFigure` that of the player with `Relation::Self`; `AnnouncerVoice` is the id of the selected `Choice`
of the `Setting` with id `announcer` in `Frame::settings.settings`, and `robot_system` while that setting is not
in the frame. A loaded sound stays loaded until the world ends.

`Private/Voices/VoicePool.h` (includes `Mixer/Buses.h`, `Voices/Spatial.h`, `Loading/Preload.h`):
```cpp
class FCyberlaneVoicePool : public FGCObject {
public:
  static constexpr int32 NumVoices = 24;
  static constexpr int32 NumSpare = 8;
  static constexpr float StealFadeSeconds = 0.025f;
  static constexpr float EndFadeSeconds = 0.040f;
  static constexpr float SilentGain = 0.01f;
  /** Makes the 32 audio components. Called once, after Buses.Build. */
  void Build(UWorld& World);
  /** Starts every sound of Audio.sounds, in the list's order; the serial of each sound it does not start is added to OutDropped, and so is the serial of every voice that has ended since the last call (the logic's pool counts a voice as sounding until it is named). */
  void Apply(const cl::view::Audio& Audio, const FCyberlaneListener& Listener, FCyberlanePreload& Sounds, const FCyberlaneBuses& Buses, double NowSeconds, TArray<uint32>& OutDropped);
  /** Fades every playing or waiting voice whose sound id is not KeepId to silence over Seconds and frees it. */
  void FadeAllExcept(FName KeepId, float Seconds);
  /** Stops every voice at once. */
  void StopAll();
  /** Voices that sound or wait for their delay; fading ones are not counted. */
  int32 NumPlaying() const;
  bool IsPlaying(uint32 Serial) const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;
};
```
One sound of `Apply`, in this order: (1) if `Sound::steals` is not 0 and that serial plays, it fades over 25 ms on
a spare component's time (it keeps its component until silent, then the component is free). (2) `Sounds.Find(id)`:
a null result drops the sound. (3) Spatial gain and pan: 1 and 0 when not `positional`, else
`CyberlaneSpatialize(Listener, pos, Audio.mono)`; a spatial gain at or below 0.01 drops the sound. (4) No free
component among the 32: dropped. (5) Otherwise it starts at `NowSeconds + max(0, delay)` on
`Buses.Submix(CyberlaneBusOf(bus, subBus))` with volume `Sound::gain` × spatial gain, pan = spatial pan ×
`panScale` (equal power: left cos((pan + 1) · π / 4), right sin((pan + 1) · π / 4)), pitch `rate` when 0.25 < rate
< 4 and 1 otherwise, and `CyberlaneSetTilt(Voice, tiltDb)`. `Sound::gain` is final before spatialisation: the
catalogue's gain is already in it. Gain and pan are fixed at the start; a one-shot does not follow the listener.
The module does not act on `Sound::priority` and `Sound::duck`; both were used by the logic.

`Private/Voices/Loops.h` (includes `Mixer/Buses.h`, `Voices/Spatial.h`, `Loading/Preload.h`):
```cpp
class FCyberlaneLoops : public FGCObject {
public:
  static constexpr float RateSeconds = 0.05f;
  static constexpr float SilentGain = 0.005f;
  /** Called once, after Buses.Build. */
  void Build(UWorld& World);
  /** Starts, moves and ends loops so that they follow Audio.loops (all loops alive this frame). */
  void Apply(const cl::view::Audio& Audio, const FCyberlaneListener& Listener, FCyberlanePreload& Sounds, const FCyberlaneBuses& Buses, float DeltaSeconds);
  /** Stops every loop at once and forgets it. */
  void StopAll();
  int32 Num() const;
  /** The gain in force of the loop with this key; 0 for an unknown key. */
  float Gain(uint32 Key) const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;
};
```
A loop of the list with a new `key`: once `Sounds.Find(id)` gives its sound it starts looping at gain 0 and pitch
`rate` on `Buses.Submix(CyberlaneBusOf(bus, SubBus::None))`. Every frame its gain approaches `Loop::gain` ×
spatial gain (1 when not `positional`) and its pan approaches the spatial pan (0 when not `positional`), both with
the time constant `Loop::smoothing`; its pitch approaches `rate` with 0.05 s, and is set at once while the gain in
force is at or below 0.005. A known key missing from the list: its gain approaches 0 with its last `smoothing`;
at or below 0.005 it stops and is forgotten. `Loop::gain` is final before spatialisation, as for a sound.

`Private/Speech/SpeechPlayer.h` (includes `Mixer/Buses.h`, `Voices/Spatial.h`, `Loading/Preload.h`,
`client/view/intents.h`):
```cpp
class FCyberlaneSpeechPlayer : public FGCObject {
public:
  static constexpr float PreviewFadeSeconds = 0.080f;
  static constexpr float FigureCutSeconds = 0.040f;
  static constexpr float AnnouncerCutSeconds = 0.060f;
  static constexpr float PositionalBase = 0.62f;
  static constexpr float PositionalShare = 0.38f;
  static constexpr float PositionalPan = 0.5f;
  /** Called once, after Buses.Build: one component for the line and one for a line that fades. */
  void Build(UWorld& World);
  /** Starts the line of Audio.lines (at most one) and reports with Send: SpeechStarted when a line begins to sound, SpeechEnded when it ended or could not be played. */
  void Apply(const cl::view::Audio& Audio, const FCyberlaneListener& Listener, FCyberlanePreload& Sounds, const FCyberlaneBuses& Buses, double NowSeconds, TFunctionRef<void(const cl::view::Intent&)> Send);
  /** Leaving a match: a line in progress is cut (announcer: stopped after 0.06 s; figure: 40 ms) and SpeechEnded is sent for it. */
  void Cut(TFunctionRef<void(const cl::view::Intent&)> Send);
  bool IsSpeaking() const;
  /** Serial of the line that sounds, 0 for none. */
  uint32 Speaking() const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;
};
```
A line of `Apply`: its bus is the `DefaultBus` of its catalogue entry (`Announcer` for `announcer/…`, `Voice` for
`voices/…`). `Sounds.Find(id)` null: `SpeechEnded{serial}` is sent at once and nothing sounds. While another line
sounds: a line of `LineKind::Preview` fades that one out over 80 ms (its `SpeechEnded` is sent) and starts; any
other kind is refused with `SpeechEnded{serial}` (the logic sends a line only after the one before ended).
Otherwise it starts now: not `positional`: volume `Line::gain`, pan 0 (an announcer's line or a preview of a mono file × √2: the browser connected them without a panner, `A/engine.ts:636, 728`, and the voice graph's equal-power panner gives each side 0.707 at its middle); `positional`: volume `Line::gain` × (0.62 +
0.38 × spatial gain), pan = spatial pan × 0.5, both from `CyberlaneSpatialize` at the start. In the frame it
starts, `SpeechStarted{serial, Info.Seconds, Info.LeadSilence}` is sent; in the frame its component has finished,
`SpeechEnded{serial}`. The queue, the breath of 0.3 s, follow-ups and subtitles are the logic's.

`Private/Music/MusicPlayer.h` (includes `Mixer/Buses.h`, `Mixer/Filters.h`, `Loading/Preload.h`):
```cpp
/** Origin when Now <= Origin, else Origin + ceil((Now - Origin + 0.04) / Grid) * Grid. Pure. */
double CyberlaneNextGridPoint(double Origin, double Now, double Grid);

struct FCyberlaneStemChange {
  double Grid = 0.0;          // seconds of the grid the change starts on; 0 = it starts 0.015 s from now
  float FadeSeconds = 0.f;    // linear: the new stem to 1, all others to 0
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
  void Apply(const cl::view::Music& Music, FCyberlanePreload& Sounds, const FCyberlaneBuses& Buses, const FCyberlaneFilters& Filters, double NowSeconds, float DeltaSeconds);
  cl::view::MusicMode Mode() const;
  /** The intensity whose stem is, or is becoming, the audible one. */
  cl::view::MusicIntensity Intensity() const;
  /** NowSeconds at which the calm stem started; negative before. */
  double GridOrigin() const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;
};
```
`view::MusicMode` against the sheet's modes: `Menu` = menu, `Match` = match, `Silent` = none, `MatchEnd` = the end
of 5.8 from its step 4 on: the stems fade, the beds move to their gain × `Music::bedLift` (time constant 0.35 s),
and 1.35 s after the mode arrived the sound `Music::stinger` plays once on the music bus at gain 0.95. Any change
between two modes other than Match to MatchEnd is the switch of 5.1. Stems go to `Filters.StemSubmix()`, menu
themes and the stinger to `Buses.Submix(ECyberlaneBus::Music)`, the beds `district_bluehour_loop` (gain 0.85) and
`district_rain_loop` (gain 1) to `Buses.Submix(ECyberlaneBus::Bed)`. Every file is asked from `Sounds.Find` each
frame until it is there (5.3: a stem that arrives late starts at the offset since the origin modulo 32 s).

`Private/Sets/<Name>.cpp` has no header. Its whole content is one registrant, with the four values of its row in
the sheet's section 9.1:
```cpp
#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, AnnouncerStadium) {
  Registry.Add(TEXT("announcer/stadium"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/announcer/stadium"), ECyberlaneBus::Announcer, false});
}
```

### 3.2 The frame of the subsystem (`Private/CyberlaneAudioSubsystem.cpp`)
`struct FCyberlaneAudioParts { FCyberlaneBuses Buses; FCyberlaneBusGains Gains; FCyberlaneLimiter Limiter;
FCyberlaneFilters Filters; FCyberlanePreload Preload; FCyberlaneVoicePool Pool; FCyberlaneLoops Loops;
FCyberlaneSpeechPlayer Speech; FCyberlaneMusicPlayer Music; FCyberlaneListener Listener;
TFunction<void(const cl::view::Intent&)> Send; double Now = 0.0; cl::view::MusicMode LastMode =
cl::view::MusicMode::Silent; TArray<uint32> Dropped; }`. `Parts` is made at the first `ApplyFrame` or `SetListener`
or `SetSend` and deleted in `Deinitialize`. `SetListener` stores focus, zoom and width; `SetSend` stores the function;
`PreloadProgress` gives `Preload.NumDone()` and `Preload.NumTotal()` (0 and 0 before the first frame). Without a
stored `Send`, reports are dropped.

`ApplyFrame(Frame)`, with `A = Frame.audio`:
1. First frame only: `Buses.Build`, `Limiter.Build`, `Filters.Build`, `Preload.Build`, `Pool.Build`, `Loops.Build`,
   `Speech.Build`, `Music.Build`.
2. `Now += Frame.delta`.
3. `Gains.Apply(A, delta, Buses)`, `Limiter.Apply(A, delta)`, `Filters.Apply(A.music, delta)`.
4. `Preload.Apply(Frame)`.
5. Mode change, comparing `A.music.mode` with `LastMode`: becoming `MatchEnd`:
   `Pool.FadeAllExcept("core_destroyed", 0.040)` and `Loops.StopAll()` (sheet 5.8, step 2). Leaving `Match` or
   `MatchEnd` for `Menu` or `Silent`: `Pool.StopAll()`, `Loops.StopAll()`, `Speech.Cut(Send)` (sheet 5.8, "Leaving
   the match"). Then `LastMode = A.music.mode`.
6. `Pool.Apply(A, Listener, Preload, Buses, Now, Dropped)`; for every serial in `Dropped`: `Send(VoiceDropped{serial})`;
   the list is emptied.
7. `Loops.Apply(A, Listener, Preload, Buses, delta)`.
8. `Speech.Apply(A, Listener, Preload, Buses, Now, Send)`.
9. `Music.Apply(A.music, Preload, Buses, Filters, Now, delta)`.

## 4. The seam
`view::Audio` (`native/client/view/audio.h`) carries the decisions, shaped by what `audio/sheet.md` found the
engine needs: per sound its bus and sub-bus, the pool's priority, what it ducks, its tilt, the voice it takes
over; loops with their smoothing; the one line to speak; the music's mode, intensity, low-pass, bass carve,
stinger and bed lift; master, bus and sub-bus gains with fast or slow moves; the limiter of the preset in force.
Back to the logic go the intents `SpeechStarted{serial, seconds, leadSilence}`, `SpeechEnded{serial}` (its queue,
the 0.3 s breath and the subtitles wait for them) and `VoiceDropped{serial}` (`native/client/view/intents.h`),
through the function CyberlaneGame hands over with `SetSend`. The listener is the camera's: its focus on the ground,
the zoom's factor of the sheet's spatialisation formula and the view's width (sheet, section 4). CyberlaneAudio does
not depend on CyberlaneGame, so CyberlaneGame hands it over with `SetListener(focus, distance / 24, max(1, aspect /
(16/9)))` after its camera step and before `ApplyFrame`, and gives the logic the same three as the intent
`CameraFocus` (whenever the camera moves, and twice a second while it rests). The logic decides at that listener which
sounds are started at all (gain above 0.01) and which figure's lines are said (gain 0.22 or more), as the browser's
did at the camera rig's focus; until the first `CameraFocus` of a match it listens at the own Operative (before, it always listened there, and a fight on the screen 32 m or more from the own figure was silent).

Outside the match's own sound (`native/client/seam/seamSound.h`, 2026-11-25): the seam lays `Frame::audio` on every
screen. Boot, Home and Room: music mode `Menu` in the menu's mix (`computeBusGains` with the menu's music gain) and the
previews as lines of kind `Preview` (a figure's select line for `VoicePreview` and `RoomFigure`, as lobby.ts played it
on a pick; `announcer/<voice>/gate_down_enemy` for `AnnouncerPreview`), which duck the music while they sound, as
engine.ts previewOperative and previewAnnouncer did. Loading: music mode `Match` in the match's mix, nothing else (the
browser's bridge switched to the match's music with the match's start, before its loading). The match's own part
(the logic's `AudioDirector`) is played from the screen `Match` on. The server sends the match's first view when the
match starts, before its loading, and the browser played the horn with it; the seam has the director hold the horn
until the screen is `Match` (`Session::startWaitsForScreen`, `AudioDirector::matchSeen`), and the start's announcer
call (2.15 s) and the own figure's line (3.8 s) follow it as they did. What the director hands out while the loading
screen stands (a player who joins late) goes back as `VoiceDropped` and `SpeechEnded`. The browser had no sound for hovering,
clicking, opening or closing a screen, the room or the countdown; the countdown's last three seconds each have a beat
since 2026-11-25 (`countdown_tick`, the seam's own as the previews are; sheet, section 11).

Every event its own sound (2026-11-25): the seam also sets `Session::everyEventSounds`, with which the match's
director (`AudioDirector::everyEvent`) asks for what the browser's game played beside its bridge and for the news
cues of the whole map; the reference client leaves it off. The rules are the sheet's section 11.

Not in the seam on purpose: the seven kinds of ducking as amounts (the logic folds them into the bus gains),
the pool's admission rules (the logic applies them and names the voice a sound takes over), the catalogue's gain
per sound id (the logic multiplies it into `Sound::gain` and `Loop::gain`).

## 5. Checks
- `import_audio.py` fails on a missing id; the catalogue's count equals the logic's (163 effects, 6 music, the
  voice and announcer lines: 548 entries).
- Automation tests (`Cyberlane.Audio`): `Cyberlane.Audio.Spatial` (in `Spatial.cpp`): `CyberlaneSpatialize`
  against the table of the sheet's section 4 (0, 11, 20, 32 and 40 m at zoom 0.65, 1 and 1.65, each within 0.001),
  mono giving pan 0, a zoom of 3 counting as 1.65; `Cyberlane.Audio.Buses` (in `Buses.cpp`): the bus tree has every
  bus of section 3.1 with the ceiling at −1.2 dB.
- A recorded match played back with the audio rendered to a file (Unreal's offline submix recording): loudness of
  the master per preset within 1 LU of the browser's recording of the same match; the list of started sounds
  equals the logic's list.

## 6. Open
- Whether Quartz holds four stems in phase over a 30-minute match on Linux is not tried yet; the fallback is one
  four-channel file per intensity set.
- No reverb exists today; if the world gets one, it is a setting that is judged by ear first.
- Before the first body is written, `CyberlaneAudio.Build.cs` needs the engine modules the bodies include
  (`AudioMixer` for submix effects and Quartz, `Json` for the catalogue), and the tilt shelf needs a per-source
  filter (the engine's source effects are in the plugin `Synthesis`, which `Cyberlane.uproject` does not enable).
  Neither is tried yet.
- `Build/import_audio.py` does not exist yet; section 2 is its design.
- CyberlaneGame sends `LoadingProgress` without the sound counts (`Game.md`, sections 3 and 4). It calls
  `SetListener` before every `ApplyFrame` and `SetSend` once.
- `Frame::settings` during a match: if the logic fills it only while the settings screen is up, the announcer
  voice for the preload is unknown until the first line names it; `Preload` then loads `robot_system` and loads a
  different voice's file when a line asks for it.
