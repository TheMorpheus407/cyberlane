/**
 * Sound catalogue and match preload tiers from Audio.md §3.1 and audio/sheet.md §10.
 * Browser sources are packages/client/src/audio/bank.ts and
 * packages/client/src/audio/matchBridge.ts (lines 46–142 and 207–234).
 */
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneSoundSetRegistry.h"
#include "UObject/GCObject.h"
#include "UObject/ObjectPtr.h"
#include "UObject/SoftObjectPath.h"
#include "client/view/audio.h"
#include "client/view/frame.h"

/** An imported sound from the catalogue. */
class USoundWave;
struct FStreamableHandle;

/** One entry of Content/Audio/catalogue.json. */
struct FCyberlaneSoundInfo {
  /** Catalogue path followed by a dot and the asset's name. */
  FSoftObjectPath Asset;

  /** Registered set whose path is the asset's directory, or NAME_None if none matches. */
  FName Set;

  /** The set's default mixer bus. */
  ECyberlaneBus DefaultBus = ECyberlaneBus::Sfx;

  /** Duration of the sound in seconds. */
  float Seconds = 0.f;

  /** Duration of leading silence in seconds. */
  float LeadSilence = 0.f;
};

/** What a match needs beyond the sets every match loads. */
struct FCyberlaneMatchSounds {
  /** Figure of the player with relation Self, or NAME_None while unknown. */
  FName OwnFigure;

  /** Figures of every player on the roster, including the own figure. */
  TArray<FName> Figures;

  /** Selected announcer voice id, with robot_system used while the setting is absent. */
  FName AnnouncerVoice;

  /** Whether the own figure, roster figures and announcer voice agree. */
  bool operator==(const FCyberlaneMatchSounds& Other) const;
};

/** The view's sound id as a name with the same characters. */
FName CyberlaneSoundName(cl::view::Text Id);

/** Returns the sound's match tier from 1 to 3, or 0 for a sound outside the tiers. */
int32 CyberlanePreloadTier(FName Id, FName Set, const FCyberlaneMatchSounds& Match);

/** Loads a match's sounds in three tiers and keeps loaded sounds until the world ends. */
class FCyberlanePreload : public FGCObject {
public:
  /** Reads Content/Audio/catalogue.json and the sound set registry once at the first frame.
   * A missing file is logged once and leaves the catalogue empty. */
  void Build();

  /** Loads each tier asynchronously, all its sounds at once, while the frame has players.
   * A roster or voice change restarts the tiers for sounds still to be loaded. */
  void Apply(const cl::view::Frame& Frame);

  /** Returns the loaded sound or nullptr. Starts loading a known id on demand and logs an unknown id once. */
  USoundWave* Find(FName Id);

  /** Catalogue entry for the id, or nullptr for an unknown id. */
  const FCyberlaneSoundInfo* Info(FName Id) const;

  /** Whether the sound with this id is loaded. */
  bool IsLoaded(FName Id) const;

  /** Number of sounds in tiers 1 to 3 of the current match, or 0 without a match. */
  int32 NumTotal() const;

  /** Number of current match tier sounds that have loaded or failed, or 0 without a match. */
  int32 NumDone() const;

  /** Nothing more will come of asking: the sound is loaded, has failed, or is not in the catalogue. */
  bool IsSettled(FName Id) const;

  /** Tier being loaded (1 to 3), 4 when all tiers are done, or 0 without a match. */
  int32 Tier() const;

  /** Figure and announcer selections for the match in force. */
  const FCyberlaneMatchSounds& Match() const;

  /** Keeps loaded sounds alive until the world ends. */
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;

  /** Name of the preload object for the reference collector. */
  virtual FString GetReferencerName() const override;

private:
  TMap<FName, FCyberlaneSoundInfo> Catalogue;
  TMap<FName, TObjectPtr<USoundWave>> LoadedSounds;
  TMap<FName, TSharedPtr<FStreamableHandle>> PendingLoads;
  TSet<FName> LoggedIds;

  FCyberlaneMatchSounds CurrentMatch;
  int32 CurrentTier = 0;
  int32 TotalSounds = 0;
  int32 DoneSounds = 0;
};
