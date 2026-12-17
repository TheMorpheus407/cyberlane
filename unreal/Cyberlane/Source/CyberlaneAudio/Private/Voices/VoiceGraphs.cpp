// The voices' MetaSound graphs, built once with the engine's builder (VoiceGraphs.h has the three shapes).
// Node classes and pin names are the engine's own (Wave Player: MetasoundWavePlayerNode.cpp; Trigger Delay, Biquad
// Filter, Multiply (Audio by Float), Add (Audio), Stereo Panner: MetasoundStandardNodes).
#include "Voices/VoiceGraphs.h"

#include "Components/AudioComponent.h"
#include "CyberlaneAudioLog.h"
#include "DSP/Filter.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "AudioDevice.h"
#include "MetasoundBuilderSubsystem.h"
#include "MetasoundOperatorCacheSubsystem.h"
#include "MetasoundSource.h"
#include "Sound/SoundSubmix.h"
#include "Sound/SoundWave.h"

namespace VoiceGraphs {
namespace {
const FLazyName Wave(TEXT("Wave"));
const FLazyName Gain(TEXT("Gain"));
const FLazyName Pan(TEXT("Pan"));
const FLazyName TiltDb(TEXT("TiltDb"));
const FLazyName PitchShift(TEXT("PitchShift"));
const FLazyName Delay(TEXT("Delay"));
const FLazyName StartTime(TEXT("StartTime"));

FName StemWave(int32 Stem) {
  static const FName Names[FCyberlaneVoiceGraphs::NumStems] = {TEXT("Wave0"), TEXT("Wave1"), TEXT("Wave2"), TEXT("Wave3")};
  return Names[Stem];
}
FName StemGain(int32 Stem) {
  static const FName Names[FCyberlaneVoiceGraphs::NumStems] = {TEXT("Gain0"), TEXT("Gain1"), TEXT("Gain2"), TEXT("Gain3")};
  return Names[Stem];
}

/** The engine's equal-power law is the stereo panner's first choice (MetasoundStereoPannerNode.cpp, EPanningLaw). */
constexpr int32 EqualPower = 0;

template <typename T>
FMetasoundFrontendLiteral Literal(T Value) {
  FMetasoundFrontendLiteral Result;
  Result.Set(Value);
  return Result;
}

/** One graph under construction; every failed step is logged once with the graph's name and fails the graph. */
struct FDraft {
  UMetaSoundSourceBuilder* Builder = nullptr;
  FName Name;
  FMetaSoundBuilderNodeOutputHandle OnPlay;
  FMetaSoundBuilderNodeInputHandle OnFinished;
  TArray<FMetaSoundBuilderNodeInputHandle> Outs;
  bool bOk = true;

  FDraft(FName InName, bool bOneShot) : Name(InName) {
    EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
    Builder = UMetaSoundBuilderSubsystem::GetChecked().CreateSourceBuilder(Name, OnPlay, OnFinished, Outs, Result, EMetaSoundOutputAudioFormat::Stereo, bOneShot);
    Check(Result, TEXT("the builder"));
    if (Outs.Num() != 2) Check(EMetaSoundBuilderResult::Failed, TEXT("two audio outputs"));
  }
  void Check(EMetaSoundBuilderResult Result, const TCHAR* What) {
    if (Result == EMetaSoundBuilderResult::Succeeded) return;
    if (bOk) UE_LOG(LogCyberlaneAudio, Error, TEXT("Voice graph %s: %s failed"), *Name.ToString(), What);
    bOk = false;
  }
  FMetaSoundBuilderNodeOutputHandle Input(FName InputName, const TCHAR* Type, const FMetasoundFrontendLiteral& Default) {
    EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
    FMetaSoundBuilderNodeOutputHandle Handle = Builder->AddGraphInputNode(InputName, Type, Default, Result);
    Check(Result, *InputName.ToString());
    return Handle;
  }
  FMetaSoundNodeHandle Node(const TCHAR* ClassName, const TCHAR* Variant, int32 MajorVersion = 1) {
    EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
    FMetaSoundNodeHandle Handle = Builder->AddNodeByClassName(FMetasoundFrontendClassName(TEXT("UE"), ClassName, Variant), Result, MajorVersion);
    Check(Result, ClassName);
    return Handle;
  }
  FMetaSoundBuilderNodeInputHandle In(const FMetaSoundNodeHandle& Of, const TCHAR* Pin) {
    EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
    FMetaSoundBuilderNodeInputHandle Handle = Builder->FindNodeInputByName(Of, Pin, Result);
    Check(Result, Pin);
    return Handle;
  }
  FMetaSoundBuilderNodeOutputHandle Out(const FMetaSoundNodeHandle& Of, const TCHAR* Pin) {
    EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
    FMetaSoundBuilderNodeOutputHandle Handle = Builder->FindNodeOutputByName(Of, Pin, Result);
    Check(Result, Pin);
    return Handle;
  }
  void Wire(const FMetaSoundBuilderNodeOutputHandle& From, const FMetaSoundBuilderNodeInputHandle& To, const TCHAR* What) {
    EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
    Builder->ConnectNodes(From, To, Result);
    Check(Result, What);
  }
  void Set(const FMetaSoundBuilderNodeInputHandle& Pin, const FMetasoundFrontendLiteral& Value, const TCHAR* What) {
    EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
    Builder->SetNodeInputDefault(Pin, Value, Result);
    Check(Result, What);
  }
  /** Audio x a gain input; the engine's node glides over one block when the gain changes. */
  FMetaSoundBuilderNodeOutputHandle Times(const FMetaSoundBuilderNodeOutputHandle& Audio, const FMetaSoundBuilderNodeOutputHandle& GainInput) {
    const FMetaSoundNodeHandle Multiply = Node(TEXT("Multiply"), TEXT("Audio by Float"));
    Wire(Audio, In(Multiply, TEXT("PrimaryOperand")), TEXT("audio into the gain"));
    Wire(GainInput, In(Multiply, TEXT("AdditionalOperands")), TEXT("the gain"));
    return Out(Multiply, TEXT("Out"));
  }
  FMetaSoundBuilderNodeOutputHandle Plus(const FMetaSoundBuilderNodeOutputHandle& A, const FMetaSoundBuilderNodeOutputHandle& B) {
    const FMetaSoundNodeHandle Add = Node(TEXT("Add"), TEXT("Audio"));
    Wire(A, In(Add, TEXT("PrimaryOperand")), TEXT("a sum's first input"));
    Wire(B, In(Add, TEXT("AdditionalOperands")), TEXT("a sum's second input"));
    return Out(Add, TEXT("Out"));
  }
};

/** A one-shot or a loop of a mono or a stereo file. */
void DraftVoice(FDraft& Draft, bool bStereo, bool bLoop) {
  const auto WaveInput = Draft.Input(Wave, TEXT("WaveAsset"), Literal(static_cast<UObject*>(nullptr)));
  const auto GainInput = Draft.Input(Gain, TEXT("Float"), Literal(1.f));
  const auto PitchInput = Draft.Input(PitchShift, TEXT("Float"), Literal(0.f));
  const auto DelayInput = Draft.Input(Delay, TEXT("Time"), Literal(0.f));
  const auto StartInput = Draft.Input(StartTime, TEXT("Time"), Literal(0.f));

  const FMetaSoundNodeHandle Wait = Draft.Node(TEXT("Trigger Delay"), TEXT(""));
  Draft.Wire(Draft.OnPlay, Draft.In(Wait, TEXT("In")), TEXT("On Play into the delay"));
  Draft.Wire(DelayInput, Draft.In(Wait, TEXT("Delay Time")), TEXT("the delay"));

  const FMetaSoundNodeHandle Player = Draft.Node(TEXT("Wave Player"), bStereo ? TEXT("Stereo") : TEXT("Mono"));
  Draft.Wire(Draft.Out(Wait, TEXT("Out")), Draft.In(Player, TEXT("Play")), TEXT("the delayed start"));
  Draft.Wire(WaveInput, Draft.In(Player, TEXT("Wave Asset")), TEXT("the wave"));
  Draft.Wire(PitchInput, Draft.In(Player, TEXT("Pitch Shift")), TEXT("the pitch"));
  Draft.Wire(StartInput, Draft.In(Player, TEXT("Start Time")), TEXT("the start time"));
  Draft.Set(Draft.In(Player, TEXT("Loop")), Literal(bLoop), TEXT("Loop"));
  if (!bLoop) Draft.Wire(Draft.Out(Player, TEXT("On Finished")), Draft.OnFinished, TEXT("On Finished"));
  if (!Draft.bOk) return;

  if (bStereo) {
    Draft.Wire(Draft.Times(Draft.Out(Player, TEXT("Out Left")), GainInput), Draft.Outs[0], TEXT("left out"));
    Draft.Wire(Draft.Times(Draft.Out(Player, TEXT("Out Right")), GainInput), Draft.Outs[1], TEXT("right out"));
    return;
  }
  const auto PanInput = Draft.Input(Pan, TEXT("Float"), Literal(0.f));
  const auto TiltInput = Draft.Input(TiltDb, TEXT("Float"), Literal(0.f));
  const FMetaSoundNodeHandle Shelf = Draft.Node(TEXT("Biquad Filter"), TEXT("Audio"), 2);
  Draft.Wire(Draft.Out(Player, TEXT("Out Mono")), Draft.In(Shelf, TEXT("In")), TEXT("audio into the shelf"));
  Draft.Set(Draft.In(Shelf, TEXT("Type")), Literal(static_cast<int32>(Audio::EBiquadFilter::HighShelf)), TEXT("the shelf's type"));
  Draft.Set(Draft.In(Shelf, TEXT("Cutoff Frequency")), Literal(FCyberlaneVoiceGraphs::TiltHz), TEXT("the shelf's frequency"));
  Draft.Wire(TiltInput, Draft.In(Shelf, TEXT("Gain")), TEXT("the tilt"));
  const FMetaSoundNodeHandle Panner = Draft.Node(TEXT("Stereo Panner"), TEXT(""));
  Draft.Wire(Draft.Times(Draft.Out(Shelf, TEXT("Out")), GainInput), Draft.In(Panner, TEXT("In")), TEXT("audio into the panner"));
  Draft.Wire(PanInput, Draft.In(Panner, TEXT("Pan Amount")), TEXT("the pan"));
  Draft.Set(Draft.In(Panner, TEXT("Panning Law")), Literal(EqualPower), TEXT("the panning law"));
  if (!Draft.bOk) return;
  Draft.Wire(Draft.Out(Panner, TEXT("Out Left")), Draft.Outs[0], TEXT("left out"));
  Draft.Wire(Draft.Out(Panner, TEXT("Out Right")), Draft.Outs[1], TEXT("right out"));
}

/** Four looping stereo players started by the same trigger, each with its gain, summed. */
void DraftStems(FDraft& Draft) {
  FMetaSoundBuilderNodeOutputHandle Left, Right;
  for (int32 Stem = 0; Stem < FCyberlaneVoiceGraphs::NumStems && Draft.bOk; ++Stem) {
    const auto WaveInput = Draft.Input(StemWave(Stem), TEXT("WaveAsset"), Literal(static_cast<UObject*>(nullptr)));
    const auto GainInput = Draft.Input(StemGain(Stem), TEXT("Float"), Literal(0.f));
    const FMetaSoundNodeHandle Player = Draft.Node(TEXT("Wave Player"), TEXT("Stereo"));
    Draft.Wire(Draft.OnPlay, Draft.In(Player, TEXT("Play")), TEXT("On Play into a stem"));
    Draft.Wire(WaveInput, Draft.In(Player, TEXT("Wave Asset")), TEXT("a stem's wave"));
    Draft.Set(Draft.In(Player, TEXT("Loop")), Literal(true), TEXT("Loop"));
    Draft.Set(Draft.In(Player, TEXT("Maintain Audio Sync")), Literal(true), TEXT("Maintain Audio Sync"));
    const auto StemLeft = Draft.Times(Draft.Out(Player, TEXT("Out Left")), GainInput);
    const auto StemRight = Draft.Times(Draft.Out(Player, TEXT("Out Right")), GainInput);
    Left = Stem == 0 ? StemLeft : Draft.Plus(Left, StemLeft);
    Right = Stem == 0 ? StemRight : Draft.Plus(Right, StemRight);
  }
  if (!Draft.bOk) return;
  Draft.Wire(Left, Draft.Outs[0], TEXT("left out"));
  Draft.Wire(Right, Draft.Outs[1], TEXT("right out"));
}

/** A sound of a drafted graph that plays into one submix and nowhere else. */
USoundBase* MakeSound(const FDraft& Draft, const TCHAR* BusName, USoundSubmix* Submix) {
  if (!Draft.bOk || !Submix) return nullptr;
  const FName SoundName(*FString::Printf(TEXT("%s_%s"), *Draft.Name.ToString(), BusName));
  USoundBase* Sound = Cast<USoundBase>(Draft.Builder->BuildNewMetaSound(SoundName).GetObject());
  if (!Sound) {
    UE_LOG(LogCyberlaneAudio, Error, TEXT("Voice graph %s: no sound was built"), *SoundName.ToString());
    return nullptr;
  }
  Sound->SoundSubmixObject = Submix;
  // A loop at gain 0 and a stem that waits for its turn must keep running.
  Sound->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
  return Sound;
}

/** Builder names are the engine's, across worlds: each Build takes its own. */
FName UniqueBuilderName(const TCHAR* Base) {
  static int32 Counter = 0;
  return FName(*FString::Printf(TEXT("Cyberlane%s%d"), Base, ++Counter));
}
}  // namespace
}  // namespace VoiceGraphs

FCyberlaneVoiceGraphs::~FCyberlaneVoiceGraphs() {
  if (UMetaSoundBuilderSubsystem* Subsystem = UMetaSoundBuilderSubsystem::Get()) {
    for (FName Name : BuilderNames) Subsystem->UnregisterBuilder(Name);
  }
}

void FCyberlaneVoiceGraphs::Build(const FCyberlaneBuses& Buses, USoundSubmix* StemSubmix) {
  using namespace VoiceGraphs;
  if (IsBuilt() || !Buses.IsBuilt()) return;
  static const TCHAR* const KindNames[NumKinds] = {TEXT("MonoShot"), TEXT("StereoShot"), TEXT("MonoLoop"), TEXT("StereoLoop")};
  for (int32 Kind = 0; Kind < NumKinds; ++Kind) {
    const bool bStereo = Kind == StereoShot || Kind == StereoLoop;
    const bool bLoop = Kind == MonoLoop || Kind == StereoLoop;
    FDraft Draft(UniqueBuilderName(KindNames[Kind]), !bLoop);
    BuilderNames.Add(Draft.Name);
    Builders.Add(Draft.Builder);
    if (Draft.bOk) DraftVoice(Draft, bStereo, bLoop);
    for (int32 Bus = 0; Bus < CyberlaneBusNum; ++Bus) {
      const ECyberlaneBus Which = static_cast<ECyberlaneBus>(Bus);
      Sounds[Kind][Bus] = MakeSound(Draft, CyberlaneBusName(Which), Buses.Submix(Which));
    }
  }
  FDraft Draft(UniqueBuilderName(TEXT("Stems")), false);
  BuilderNames.Add(Draft.Name);
  Builders.Add(Draft.Builder);
  if (Draft.bOk) DraftStems(Draft);
  StemSound = MakeSound(Draft, TEXT("Music"), StemSubmix);

  // A graph's first play would wait for its operators to be built: the engine keeps some ready from here on, as
  // many as each kind is likely to play at once on one bus (a voice that ends hands its operators back).
  UWorld* World = Buses.Output() ? Buses.Output()->GetTypedOuter<UWorld>() : nullptr;
  FAudioDeviceHandle Device = World ? World->GetAudioDevice() : FAudioDeviceHandle();
  UMetaSoundCacheSubsystem* Cache = Device.IsValid() ? Device->GetSubsystem<UMetaSoundCacheSubsystem>() : nullptr;
  if (!Cache) return;
  static constexpr int32 ReadyOperators[NumKinds] = {6, 2, 2, 2};
  for (int32 Kind = 0; Kind < NumKinds; ++Kind) {
    for (const TObjectPtr<USoundBase>& Sound : Sounds[Kind]) {
      if (UMetaSoundSource* Source = Cast<UMetaSoundSource>(Sound)) Cache->PrecacheMetaSound(Source, ReadyOperators[Kind]);
    }
  }
  if (UMetaSoundSource* Source = Cast<UMetaSoundSource>(StemSound)) Cache->PrecacheMetaSound(Source, 1);
}

bool FCyberlaneVoiceGraphs::IsBuilt() const {
  return !Builders.IsEmpty();
}

UAudioComponent* FCyberlaneVoiceGraphs::MakeVoice(UWorld& World) {
  UObject* Outer = World.GetWorldSettings() ? static_cast<UObject*>(World.GetWorldSettings()) : &World;
  UAudioComponent* Voice = NewObject<UAudioComponent>(Outer, NAME_None, RF_Transient);
  Voice->bAutoActivate = false;
  Voice->bAutoDestroy = false;
  Voice->bAllowSpatialization = false;
  // Plays through a pause and takes no world effect: the mix is this module's alone.
  Voice->bIsUISound = true;
  Voice->bReverb = false;
  Voice->RegisterComponentWithWorld(&World);
  return Voice;
}

bool FCyberlaneVoiceGraphs::Start(UAudioComponent& Voice, const FCyberlaneVoiceStart& Start) const {
  if (!Start.Wave) return false;
  const bool bStereo = Start.Wave->NumChannels >= 2;
  const EKind Kind = Start.bLoop ? (bStereo ? StereoLoop : MonoLoop) : (bStereo ? StereoShot : MonoShot);
  USoundBase* Sound = Sounds[Kind][static_cast<uint8>(Start.Bus)];
  if (!Sound) return false;
  using namespace VoiceGraphs;
  Voice.SetSound(Sound);
  Voice.Priority = Start.Priority;
  Voice.SetVolumeMultiplier(1.f);
  Voice.SetObjectParameter(Wave, Start.Wave);
  Voice.SetFloatParameter(Gain, Start.Gain);
  Voice.SetFloatParameter(PitchShift, Semitones(PlayableRate(Start.Rate)));
  Voice.SetFloatParameter(Delay, FMath::Max(Start.Delay, 0.f));
  Voice.SetFloatParameter(StartTime, FMath::Max(Start.StartTime, 0.f));
  if (!bStereo) {
    Voice.SetFloatParameter(Pan, FMath::Clamp(Start.Pan, -1.f, 1.f));
    Voice.SetFloatParameter(TiltDb, Start.TiltDb);
  }
  Voice.Play();
  return true;
}

bool FCyberlaneVoiceGraphs::StartStems(UAudioComponent& Voice, TConstArrayView<USoundWave*> Waves, TConstArrayView<float> Gains) const {
  if (!StemSound || Waves.Num() != NumStems || Gains.Num() != NumStems) return false;
  Voice.SetSound(StemSound);
  Voice.Priority = 100.f;
  Voice.SetVolumeMultiplier(1.f);
  for (int32 Stem = 0; Stem < NumStems; ++Stem) {
    Voice.SetObjectParameter(VoiceGraphs::StemWave(Stem), Waves[Stem]);
    Voice.SetFloatParameter(VoiceGraphs::StemGain(Stem), Gains[Stem]);
  }
  Voice.Play();
  return true;
}

void FCyberlaneVoiceGraphs::SetGain(UAudioComponent& Voice, float Gain) {
  Voice.SetFloatParameter(VoiceGraphs::Gain, Gain);
}

void FCyberlaneVoiceGraphs::SetPan(UAudioComponent& Voice, float Pan) {
  Voice.SetFloatParameter(VoiceGraphs::Pan, FMath::Clamp(Pan, -1.f, 1.f));
}

void FCyberlaneVoiceGraphs::SetRate(UAudioComponent& Voice, float Rate) {
  Voice.SetFloatParameter(VoiceGraphs::PitchShift, Semitones(PlayableRate(Rate)));
}

void FCyberlaneVoiceGraphs::SetStemGain(UAudioComponent& Voice, int32 Stem, float Gain) {
  Voice.SetFloatParameter(VoiceGraphs::StemGain(Stem), Gain);
}

float FCyberlaneVoiceGraphs::PlayableRate(float Rate) {
  return Rate > 0.25f && Rate < 4.f ? Rate : 1.f;
}

float FCyberlaneVoiceGraphs::Semitones(float Rate) {
  return 12.f * FMath::Log2(Rate);
}

void FCyberlaneVoiceGraphs::AddReferencedObjects(FReferenceCollector& Collector) {
  for (auto& PerBus : Sounds) {
    for (auto& Sound : PerBus) Collector.AddReferencedObject(Sound);
  }
  Collector.AddReferencedObject(StemSound);
  Collector.AddReferencedObjects(Builders);
}

FString FCyberlaneVoiceGraphs::GetReferencerName() const {
  return TEXT("FCyberlaneVoiceGraphs");
}
