/**
 * Master and bus gains follow Audio.md §3.1 and audio/sheet.md §§2.3–2.4.
 * Sub-bus gains and their time constants follow audio/sheet.md §2.1.
 * Browser references are packages/client/src/audio/engine.ts:255-271
 * and packages/client/src/audio/mixModel.ts:167-202.
 */
#pragma once

#include "CoreMinimal.h"
#include "client/view/audio.h"
#include "Mixer/Buses.h"

/** Moves Current toward Target by the fraction 1 - exp(-DeltaSeconds / TimeConstant).
 * Both times are in seconds. A nonpositive time constant gives Target immediately. */
float CyberlaneApproach(float Current, float Target, float DeltaSeconds, float TimeConstant);

/** Converts decibels to linear gain as 10^(Db / 20). */
float CyberlaneDbToGain(float Db);

/** The bus time constant is 0.018 s when bFast is set and 0.11 s otherwise. */
float CyberlaneBusTimeConstant(bool bFast);

/** Linear gain relative to the parent bus, 10^(-|SubBusDb| / 20), for a cut in decibels. */
float CyberlaneSubBusGain(float SubBusDb);

/** OwnCast uses 0.012 s when the linear target is below the current gain and 0.065 s otherwise.
 * Incoming uses 0.012 s when the linear target is below 0.99 and 0.09 s otherwise.
 * Crowd and Ambient use 0.14 s. None uses 0 s. */
float CyberlaneSubBusTimeConstant(cl::view::SubBus SubBus, float CurrentGain, float TargetGain);

/** The linear gains in force for the master, six buses and four sub-buses. */
class FCyberlaneBusGains {
public:
  /** Time constant in seconds for the master gain. */
  static constexpr float MasterSeconds = 0.025f;

  /** Moves the master toward Audio.master and the six buses toward Audio.busGain using Audio.busFast.
     * Each sub-bus target comes from Audio.subBusDb indexed by SubBus - 1. DeltaSeconds is the frame duration in seconds.
     * Applies the gains to Buses and passes Audio.mono to Buses.SetMono. The first call sets every gain to its target. */
  void Apply(const cl::view::Audio& Audio, float DeltaSeconds, FCyberlaneBuses& Buses);

  /** Current linear gain of the bus, relative to its parent for a sub-bus. */
  float Gain(ECyberlaneBus Bus) const;

  /** Current linear master gain. */
  float Master() const;

private:
  float MasterGain = 1.f;
  float BusGains[cl::view::kBusCount] = {1.f, 1.f, 1.f, 1.f, 1.f, 1.f};
  float SubBusGains[4] = {1.f, 1.f, 1.f, 1.f};
  bool bHasApplied = false;
};
