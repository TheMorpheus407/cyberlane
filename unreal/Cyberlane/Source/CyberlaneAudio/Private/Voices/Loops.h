/** The loops of the world (drones, the swarm, an Uplink channel): Audio.md section 3.1, audio/sheet.md section 8.
 *  Browser: A/engine.ts:446-489, A/matchBridge.ts:575-611. Which loops live and what each follows is the logic's. */
#pragma once

#include "CoreMinimal.h"
#include "Loading/Preload.h"
#include "UObject/GCObject.h"
#include "Voices/Spatial.h"
#include "Voices/VoiceGraphs.h"
#include "client/view/audio.h"

class UAudioComponent;

class FCyberlaneLoops : public FGCObject {
public:
  /** Time constant of a change of rate while the loop is audible. */
  static constexpr float RateSeconds = 0.05f;
  /** At or below this gain a loop is silent: its rate is set at once, and a loop that left the list ends. */
  static constexpr float SilentGain = 0.005f;

  /** Called once, after Buses.Build. */
  void Build(UWorld& World);
  /** Starts, moves and ends loops so that they follow Audio.loops (all loops alive this frame). */
  void Apply(const cl::view::Audio& Audio, const FCyberlaneListener& Listener, FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, float DeltaSeconds);
  /** Stops every loop at once and forgets it. */
  void StopAll();
  int32 Num() const;
  /** The gain in force of the loop with this key; 0 for an unknown key. */
  float Gain(uint32 Key) const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;

private:
  struct FLoop {
    uint32 Key = 0;
    TObjectPtr<UAudioComponent> Component;
    /** In force this frame. */
    float Gain = 0.f;
    float Pan = 0.f;
    float Rate = 1.f;
    /** As last handed to the voice: a value at rest costs no command. */
    float SentGain = 0.f;
    float SentPan = 0.f;
    float SentRate = 1.f;
    /** Hands gain, pan and rate to the voice where they moved since they were last sent. */
    void Send();
    /** The time constant of its last frame in the list: it fades out with it. */
    float Smoothing = 0.08f;
    bool bSounding = false;
    bool bListed = false;
  };
  UAudioComponent* TakeComponent();

  /** The components were made in this world; it is not kept alive from here. */
  TWeakObjectPtr<UWorld> World;
  TArray<FLoop> Alive;
  /** Components of ended loops, for the next one. */
  TArray<TObjectPtr<UAudioComponent>> Spare;
};
