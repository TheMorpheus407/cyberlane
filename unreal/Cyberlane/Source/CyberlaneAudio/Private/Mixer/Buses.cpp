// Cyberlane's mixer graph, Audio.md §3.1 and audio/sheet.md §2.1.
// A/mixModel.ts:4 and A/engine.ts:180-187 define the six buses. A/engine.ts:189-225 wires their sub-buses.
// A/engine.ts:160-170, 420-422 gives the signal chain and its -1.2 dB ceiling. A/engine.ts:239-240 sets mono.
// Filters.cpp owns the sheet's "Processing" column and tilt. VoicePool.cpp applies each
// voice's gain, pan, rate and delay. The view resolves "no flag" to SubBus::None and
// supplies ducking and density as gains. BusGains.cpp applies their time constants.
#include "Mixer/Buses.h"

#include "AudioDevice.h"
#include "AudioDeviceManager.h"
#include "Engine/World.h"
#include "CyberlaneAudioLog.h"
#include "Mixer/BusEffect.h"
#include "Sound/SoundSubmix.h"

namespace Buses {
namespace {
using EBus = ECyberlaneBus;
using ESub = cl::view::SubBus;

struct FBusRow {
  const TCHAR* Name;
  EBus Parent;
  ESub Sub;
};

constexpr FBusRow Rows[] = {
    {TEXT("Protected"), EBus::Protected, ESub::None},
    {TEXT("Sfx"), EBus::Sfx, ESub::None},
    {TEXT("Bed"), EBus::Bed, ESub::None},
    {TEXT("Music"), EBus::Music, ESub::None},
    {TEXT("Announcer"), EBus::Announcer, ESub::None},
    {TEXT("Voice"), EBus::Voice, ESub::None},
    {TEXT("OwnCast"), EBus::Protected, ESub::OwnCast},
    {TEXT("Incoming"), EBus::Protected, ESub::Incoming},
    {TEXT("Crowd"), EBus::Sfx, ESub::Crowd},
    {TEXT("Ambient"), EBus::Sfx, ESub::Ambient},
};
static_assert(UE_ARRAY_COUNT(Rows) == CyberlaneBusNum);
// Both the view and the registry use these indices when addressing the mixer.
static_assert(static_cast<uint8>(EBus::Protected) == 0);
static_assert(static_cast<uint8>(EBus::Sfx) == 1);
static_assert(static_cast<uint8>(EBus::Bed) == 2);
static_assert(static_cast<uint8>(EBus::Music) == 3);
static_assert(static_cast<uint8>(EBus::Announcer) == 4);
static_assert(static_cast<uint8>(EBus::Voice) == 5);
static_assert(static_cast<uint8>(EBus::OwnCast) == 6);
static_assert(static_cast<uint8>(EBus::Incoming) == 7);
static_assert(static_cast<uint8>(EBus::Crowd) == 8);
static_assert(static_cast<uint8>(EBus::Ambient) == 9);

USoundSubmix* MakeSubmix(UWorld& World, const TCHAR* Name, USoundSubmix* Parent) {
  const FName UniqueName = MakeUniqueObjectName(&World, USoundSubmix::StaticClass(), FName(Name));
  USoundSubmix* Node = NewObject<USoundSubmix>(&World, UniqueName, RF_Transient);
  if (Parent) {
    Node->ParentSubmix = Parent;
    Parent->ChildSubmixes.Add(Node);
  }
  return Node;
}

/** A gain nearer than this to the one in force is not sent again (a step of -80 dB). */
constexpr float GainStep = 1e-4f;

/** Sends a gain to the engine when it differs from the one sent before; reaching or leaving silence is always sent. */
void SendGain(USoundSubmix* Node, float& Sent, float Linear) {
  if (!Node || (FMath::Abs(Sent - Linear) < GainStep && (Linear == 0.f) == (Sent == 0.f))) {
    return;
  }
  Sent = Linear;
  Node->SetSubmixOutputVolume(Node->GetOuter(), Linear);
}
}  // namespace
}  // namespace Buses

ECyberlaneBus CyberlaneBusOf(cl::view::Bus Bus, cl::view::SubBus SubBus) {
  const Buses::EBus Main = static_cast<Buses::EBus>(Bus);
  for (int32 Index = static_cast<int32>(Buses::EBus::OwnCast); Index < CyberlaneBusNum; ++Index) {
    if (Buses::Rows[Index].Parent == Main && Buses::Rows[Index].Sub == SubBus) {
      return static_cast<Buses::EBus>(Index);
    }
  }
  return Main;
}

ECyberlaneBus CyberlaneBusParent(ECyberlaneBus Bus) {
  return Buses::Rows[static_cast<uint8>(Bus)].Parent;
}

const TCHAR* CyberlaneBusName(ECyberlaneBus Bus) {
  return Buses::Rows[static_cast<uint8>(Bus)].Name;
}

void FCyberlaneBuses::Build(UWorld& World) {
  if (IsBuilt()) {
    return;
  }
  OutputSubmix = Buses::MakeSubmix(World, TEXT("CyberlaneOutput"), nullptr);
  SumSubmix = Buses::MakeSubmix(World, TEXT("CyberlaneSum"), Output());
  for (int32 Index = 0; Index < CyberlaneBusNum; ++Index) {
    const Buses::EBus Bus = static_cast<Buses::EBus>(Index);
    const Buses::EBus Parent = CyberlaneBusParent(Bus);
    BusSubmixes[Index] = Buses::MakeSubmix(World, CyberlaneBusName(Bus), Parent == Bus ? Sum() : Submix(Parent));
  }

  MonoPreset = NewObject<UCyberlaneBusEffectPreset>(Sum(), NAME_None, RF_Transient);
  MonoPreset->Settings.bMono = bMonoEnabled;
  MonoPreset->Init();
  SumSubmix->SubmixEffectChain.Add(MonoPreset);
  // The ceiling is the output's volume from its first buffer on (a volume set after registering reaches the engine a
  // moment later, or not at all while the registering is still queued).
  OutputSubmix->OutputVolumeModulation.Value = CeilingDb;
}

USoundSubmix* FCyberlaneBuses::AddOutputTap() {
  if (!IsBuilt() || bRegistered) {
    return nullptr;
  }
  if (!TapSubmix) {
    TapSubmix = Buses::MakeSubmix(*CastChecked<UWorld>(OutputSubmix->GetOuter()), TEXT("CyberlaneTap"), nullptr);
    OutputSubmix->ParentSubmix = TapSubmix;
    TapSubmix->ChildSubmixes.Add(OutputSubmix);
  }
  return TapSubmix;
}

USoundSubmix* FCyberlaneBuses::AddBelow(ECyberlaneBus Parent, const TCHAR* Name) {
  USoundSubmix* ParentSubmix = Submix(Parent);
  if (!ParentSubmix || bRegistered) {
    return nullptr;
  }
  USoundSubmix* Node = Buses::MakeSubmix(*CastChecked<UWorld>(ParentSubmix->GetOuter()), Name, ParentSubmix);
  FurtherSubmixes.Add(Node);
  return Node;
}

FCyberlaneBuses::~FCyberlaneBuses() {
  // The device keeps a mixer for every registered submix; this world's go with it, children before parents.
  UWorld* World = bRegistered && OutputSubmix ? Cast<UWorld>(OutputSubmix->GetOuter()) : nullptr;
  FAudioDeviceHandle Device = World ? World->GetAudioDevice() : FAudioDeviceHandle();
  if (!Device.IsValid()) {
    return;
  }
  for (const auto& Node : FurtherSubmixes) {
    Device->UnregisterSoundSubmix(Node.Get(), false);
  }
  for (int32 Index = CyberlaneBusNum - 1; Index >= 0; --Index) {
    Device->UnregisterSoundSubmix(BusSubmixes[Index].Get(), false);
  }
  Device->UnregisterSoundSubmix(Sum(), false);
  Device->UnregisterSoundSubmix(Output(), false);
  if (TapSubmix) {
    Device->UnregisterSoundSubmix(TapSubmix, false);
  }
}

void FCyberlaneBuses::Register() {
  if (!IsBuilt() || bRegistered) {
    return;
  }
  bRegistered = true;
  UWorld* World = CastChecked<UWorld>(OutputSubmix->GetOuter());
  FAudioDeviceHandle Device = World->GetAudioDevice();
  if (!Device.IsValid()) {
    UE_LOG(LogCyberlaneAudio, Display, TEXT("No audio device: the buses exist and nothing sounds"));
    return;
  }
  // Parents before children. The engine makes each submix's effects from the presets in its chain as it registers it;
  // an effect added in the same frame after this call would not find the submix yet (registering is queued).
  if (TapSubmix) {
    Device->RegisterSoundSubmix(TapSubmix, true);
  }
  Device->RegisterSoundSubmix(Output(), true);
  Device->RegisterSoundSubmix(Sum(), true);
  for (const auto& Node : BusSubmixes) {
    Device->RegisterSoundSubmix(Node.Get(), true);
  }
  for (const auto& Node : FurtherSubmixes) {
    Device->RegisterSoundSubmix(Node.Get(), true);
  }
  // 24 one-shots, 8 that fade, the loops, two lines and the music can ask at once (DefaultEngine.ini allows 64).
  UE_LOG(LogCyberlaneAudio, Display, TEXT("Buses registered: %d submixes, %d Hz, the device plays %d sources at once"), 2 + CyberlaneBusNum + FurtherSubmixes.Num(),
         static_cast<int32>(Device->GetSampleRate()), Device->GetMaxChannels());
}

bool FCyberlaneBuses::IsBuilt() const {
  return OutputSubmix != nullptr;
}

USoundSubmix* FCyberlaneBuses::Submix(ECyberlaneBus Bus) const {
  return BusSubmixes[static_cast<uint8>(Bus)].Get();
}

USoundSubmix* FCyberlaneBuses::Sum() const {
  return SumSubmix.Get();
}
USoundSubmix* FCyberlaneBuses::Output() const {
  return OutputSubmix.Get();
}

void FCyberlaneBuses::SetGain(ECyberlaneBus Bus, float Linear) {
  Buses::SendGain(Submix(Bus), SentGains[static_cast<uint8>(Bus)], Linear);
}

void FCyberlaneBuses::SetMasterGain(float Linear) {
  Buses::SendGain(Sum(), SentGains[CyberlaneBusNum], Linear);
}

void FCyberlaneBuses::SetMono(bool bMono) {
  if (bMonoEnabled == bMono) {
    return;
  }
  bMonoEnabled = bMono;
  if (MonoPreset) {
    FCyberlaneBusEffectSettings Settings;
    Settings.bMono = bMono;
    MonoPreset->SetSettings(Settings);
  }
}

bool FCyberlaneBuses::IsMono() const {
  return bMonoEnabled;
}

USoundSubmix* FCyberlaneBuses::ParentOf(ECyberlaneBus Bus) const {
  const USoundSubmix* Node = Submix(Bus);
  return Node ? Cast<USoundSubmix>(Node->ParentSubmix.Get()) : nullptr;
}

float FCyberlaneBuses::CeilingGain() const {
  static_assert(CeilingDb == -1.2f);
  return FMath::Pow(10.f, CeilingDb / 20.f);
}

void FCyberlaneBuses::AddReferencedObjects(FReferenceCollector& Collector) {
  for (auto& Node : BusSubmixes) {
    Collector.AddReferencedObject(Node);
  }
  Collector.AddReferencedObject(SumSubmix);
  Collector.AddReferencedObject(OutputSubmix);
  Collector.AddReferencedObject(MonoPreset);
  Collector.AddReferencedObjects(FurtherSubmixes);
  Collector.AddReferencedObject(TapSubmix);
}

FString FCyberlaneBuses::GetReferencerName() const {
  return TEXT("FCyberlaneBuses");
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace Buses {
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneBusTest, "Cyberlane.Audio.Buses", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyberlaneBusTest::RunTest(const FString&) {
  using EMain = cl::view::Bus;
  UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
  if (!TestNotNull(TEXT("Mixer test world"), World)) {
    return false;
  }
  {
    FCyberlaneBuses Buses;
    Buses.Build(*World);
    TestNotNull(TEXT("Output submix"), Buses.Output());
    if (TestNotNull(TEXT("Master sum"), Buses.Sum())) {
      TestTrue(TEXT("Master sum feeds the output"), Buses.Sum()->ParentSubmix.Get() == Buses.Output());
    }
    for (int32 Index = 0; Index < CyberlaneBusNum; ++Index) {
      const EBus Bus = static_cast<EBus>(Index);
      USoundSubmix* Expected = Buses.Sum();
      if (Bus == EBus::OwnCast || Bus == EBus::Incoming) {
        Expected = Buses.Submix(EBus::Protected);
      } else if (Bus == EBus::Crowd || Bus == EBus::Ambient) {
        Expected = Buses.Submix(EBus::Sfx);
      }
      TestNotNull(CyberlaneBusName(Bus), Buses.Submix(Bus));
      TestEqual(CyberlaneBusName(Bus), Buses.ParentOf(Bus), Expected);
    }
    TestEqual(TEXT("Ceiling gain"), Buses.CeilingGain(), 0.871f, 0.001f);
    struct FRoute {
      EMain Main;
      ESub Sub;
      EBus Expected;
    };
    constexpr FRoute Routes[] = {
        {EMain::Protected, ESub::Incoming, EBus::Incoming},
        {EMain::Protected, ESub::OwnCast, EBus::OwnCast},
        {EMain::Sfx, ESub::Crowd, EBus::Crowd},
        {EMain::Sfx, ESub::Ambient, EBus::Ambient},
        {EMain::Sfx, ESub::OwnCast, EBus::Sfx},
        {EMain::Protected, ESub::Crowd, EBus::Protected},
        {EMain::Bed, ESub::Ambient, EBus::Bed},
    };
    for (const FRoute& Route : Routes) {
      TestEqual(TEXT("Source routing"), CyberlaneBusOf(Route.Main, Route.Sub), Route.Expected);
    }
  }
  World->DestroyWorld(false);
  return true;
}
}  // namespace Buses
#endif
