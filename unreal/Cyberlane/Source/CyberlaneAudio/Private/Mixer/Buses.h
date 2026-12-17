/** Mixer buses and the submix chain from Audio.md section 3.1 and audio/sheet.md section 2.1.
 *  Main buses (A/mixModel.ts:4, A/engine.ts:180-187) and sub-buses (A/engine.ts:189-225).
 *  Output chain and ceiling (A/engine.ts:160-170, 420-422) and mono sum (A/engine.ts:239-240).
 */
#pragma once

#include "CoreMinimal.h"
#include "Containers/StaticArray.h"
#include "CyberlaneSoundSetRegistry.h"
#include "UObject/GCObject.h"
#include "UObject/ObjectPtr.h"
#include "client/view/audio.h"

/** Collector for the graph's submix references. */
class FReferenceCollector;
/** A node in the submix graph. */
class USoundSubmix;
/** World whose audio device plays the mix. */
class UWorld;

/** Number of routable buses, including the four sub-buses. */
inline constexpr int32 CyberlaneBusNum = 10;

/** OwnCast and Incoming route below Protected, Crowd and Ambient below Sfx. Every other pair uses Bus itself. */
ECyberlaneBus CyberlaneBusOf(cl::view::Bus Bus, cl::view::SubBus SubBus);

/** Protected for OwnCast and Incoming, Sfx for Crowd and Ambient, and the bus itself for the six main buses. */
ECyberlaneBus CyberlaneBusParent(ECyberlaneBus Bus);

/** "Protected", "Sfx", "Bed", "Music", "Announcer", "Voice", "OwnCast", "Incoming", "Crowd", or "Ambient". */
const TCHAR* CyberlaneBusName(ECyberlaneBus Bus);

/** The ten bus submixes feed the sum and the limited output. */
class FCyberlaneBuses : public FGCObject {
public:
  /** Fixed ceiling after the limiter, in dB. */
  static constexpr float CeilingDb = -1.2f;

  /** Makes the ten bus submixes, the sum and the output on the first frame. They are not the device's yet: the parts
   *  that own an effect put its preset into a submix's SubmixEffectChain first (Limiter, Filters), then Register hands
   *  the tree over. */
  void Build(UWorld& World);

  /** One more submix below a bus (the stems' below Music). Between Build and Register only; null afterwards. */
  USoundSubmix* AddBelow(ECyberlaneBus Parent, const TCHAR* Name);

  /** A submix behind the output, after its limiter and its ceiling: what a listener of the finished mix taps (the
   *  engine hands a submix's audio to a recording before that submix's own volume). Between Build and Register only. */
  USoundSubmix* AddOutputTap();

  /** Registers every submix with the world's audio device, which makes the effects of their chains, and sets the ceiling. Called once, after every part's Build. */
  void Register();

  /** Whether the submix graph has been built. */
  bool IsBuilt() const;

  /** The submix that receives sources routed to Bus. */
  USoundSubmix* Submix(ECyberlaneBus Bus) const;

  /** The six main buses meet here at the master gain. */
  USoundSubmix* Sum() const;

  /** The sum feeds this submix, which applies the limiter and fixed ceiling before the device. */
  USoundSubmix* Output() const;

  /** Sets the bus submix's output volume in linear gain; the engine glides to it within one of its buffers. */
  void SetGain(ECyberlaneBus Bus, float Linear);

  /** Sets the sum's output volume in linear gain. */
  void SetMasterGain(float Linear);

  /** In mono, both output channels carry (left + right) / 2 of the sum. */
  void SetMono(bool bMono);

  /** Whether the sum is in mono. */
  bool IsMono() const;

  /** The built parent is Sum() for each main bus and its parent bus's submix for each sub-bus. */
  USoundSubmix* ParentOf(ECyberlaneBus Bus) const;

  /** The output's linear volume as built, 10^(CeilingDb / 20), approximately 0.871. */
  float CeilingGain() const;

  /** Takes the registered submixes from the audio device again (the subsystem ends its parts while the world lives). */
  virtual ~FCyberlaneBuses() override;

  /** Keeps the graph's submixes alive during garbage collection. */
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;

  /** Identifies the owner of the submix references to the garbage collector. */
  virtual FString GetReferencerName() const override;

private:
  TStaticArray<TObjectPtr<USoundSubmix>, CyberlaneBusNum> BusSubmixes{};
  TObjectPtr<USoundSubmix> SumSubmix = nullptr;
  TObjectPtr<USoundSubmix> OutputSubmix = nullptr;
  /** On the sum: the fold to mono, switched by SetMono (Mixer/BusEffect.h). */
  TObjectPtr<class UCyberlaneBusEffectPreset> MonoPreset = nullptr;
  /** The gains last handed to the engine, so that a gain at rest costs no command: ten buses, then the sum. */
  TStaticArray<float, CyberlaneBusNum + 1> SentGains{InPlace, 1.f};
  /** Made by AddOutputTap; null without one. */
  TObjectPtr<USoundSubmix> TapSubmix = nullptr;
  /** Submixes made by AddBelow. */
  TArray<TObjectPtr<USoundSubmix>> FurtherSubmixes;
  bool bMonoEnabled = false;
  bool bRegistered = false;
};
