// Match sound catalogue, async loading and progress. Audio.md §3.1 and audio/sheet.md §10.
// Browser references: audio/bank.ts and audio/matchBridge.ts (46–142, 207–234).
#include "Loading/Preload.h"

#include "Algo/BinarySearch.h"
#include "Containers/StringView.h"
#include "CyberlaneAudioLog.h"
#include "Dom/JsonObject.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/PathViews.h"
#include "Misc/Paths.h"
#include "Misc/StringBuilder.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundWave.h"

namespace Preload {
namespace {
constexpr int32 AllTiersDone = 4;

void WarnOnce(TSet<FName>& Seen, FName Key, const TCHAR* Reason) {
  bool bAlreadyLogged = false;
  Seen.Add(Key, &bAlreadyLogged);
  if (!bAlreadyLogged) UE_LOG(LogCyberlaneAudio, Warning, TEXT("%s (%s)"), Reason, *Key.ToString());
}

// Sorted for case-insensitive binary search.
constexpr FStringView FirstTierEffects[] = {
    TEXT("confirm_assist"),
    TEXT("confirm_deny"),
    TEXT("confirm_kill"),
    TEXT("confirm_lasthit"),
    TEXT("core_alarm"),
    TEXT("countdown_tick"),
    TEXT("heal_pulse"),
    TEXT("heavy_hit_impact"),
    TEXT("incoming_damage"),
    TEXT("incoming_damage_2"),
    TEXT("incoming_damage_3"),
    TEXT("incoming_damage_4"),
    TEXT("incoming_damage_light_1"),
    TEXT("incoming_damage_light_2"),
    TEXT("incoming_damage_light_3"),
    TEXT("incoming_damage_light_4"),
    TEXT("incoming_damage_low"),
    TEXT("incoming_damage_low_2"),
    TEXT("incoming_damage_low_3"),
    TEXT("incoming_distress"),
    TEXT("kinetic_cast"),
    TEXT("kinetic_hit"),
    TEXT("low_health_pulse"),
    TEXT("match_start_horn"),
    TEXT("op_attack_melee"),
    TEXT("op_attack_ranged"),
    TEXT("op_death_ally"),
    TEXT("op_death_enemy"),
    TEXT("op_hit"),
    TEXT("op_respawn"),
    TEXT("override_cast"),
    TEXT("override_hit"),
    TEXT("own_hit_confirm"),
    TEXT("own_hit_heavy"),
    TEXT("prog_cc_hit"),
    TEXT("prog_circle_warn"),
    TEXT("prog_cone_ally"),
    TEXT("prog_cone_enemy"),
    TEXT("prog_line_ally"),
    TEXT("prog_line_enemy"),
    TEXT("prog_move_blink"),
    TEXT("prog_move_dash"),
    TEXT("prog_nova_ally"),
    TEXT("prog_nova_enemy"),
    TEXT("prog_target_ally"),
    TEXT("prog_target_enemy"),
    TEXT("shield_hit"),
    TEXT("shield_up"),
    TEXT("structure_hit"),
    TEXT("structure_target_warning"),
    TEXT("tech_cast"),
    TEXT("tech_hit"),
    TEXT("ui_insufficient"),
    TEXT("ui_ping"),
    TEXT("ui_purchase"),
    TEXT("ui_quote"),
    TEXT("uplink_arrive"),
    TEXT("uplink_break"),
    TEXT("uplink_channel_loop"),
    TEXT("uplink_depart"),
    TEXT("wrecker_collapse"),
    TEXT("wrecker_despawn"),
    TEXT("wrecker_ground_impact"),
};
static_assert(UE_ARRAY_COUNT(FirstTierEffects) == 63);

constexpr FStringView FirstTierEvents[] = {
    TEXT("core_destroyed_enemy"),
    TEXT("core_destroyed_own"),
    TEXT("core_exposed_enemy"),
    TEXT("core_exposed_own"),
    TEXT("core_sealed_enemy"),
    TEXT("core_sealed_own"),
    TEXT("core_under_fire_own"),
    TEXT("death_ally"),
    TEXT("death_you"),
    TEXT("defeat"),
    TEXT("first_wave"),
    TEXT("gate_down_enemy"),
    TEXT("gate_down_own"),
    TEXT("gate_restored_enemy"),
    TEXT("gate_restored_own"),
    TEXT("kill_ally"),
    TEXT("kill_you"),
    TEXT("lane_bottom"),
    TEXT("lane_top"),
    TEXT("match_start"),
    TEXT("multi2_enemy"),
    TEXT("multi2_own"),
    TEXT("node_destroyed_enemy"),
    TEXT("node_lost_own"),
    TEXT("relay_captured_enemy"),
    TEXT("relay_captured_own"),
    TEXT("victory"),
    TEXT("wrecker_spawned"),
    TEXT("wrecker_taken_enemy"),
    TEXT("wrecker_taken_own"),
};
static_assert(UE_ARRAY_COUNT(FirstTierEvents) == 30);

bool ContainsId(TConstArrayView<FStringView> Ids, FStringView Id) {
  return Algo::BinarySearch(Ids, Id, [](FStringView A, FStringView B) { return A.Compare(B, ESearchCase::IgnoreCase) < 0; }) != INDEX_NONE;
}

FStringView WithoutTake(FStringView Cue) {
  constexpr FStringView Second = TEXT("_2");
  constexpr FStringView Third = TEXT("_3");
  if (Cue.EndsWith(Second)) return Cue.LeftChop(Second.Len());
  if (Cue.EndsWith(Third)) return Cue.LeftChop(Third.Len());
  return Cue;
}

bool MatchesName(FStringView Text, FName Name) {
  if (Name.IsNone()) return false;
  FNameBuilder Buffer;
  Name.AppendString(Buffer);
  return Text.Equals(Buffer.ToView(), ESearchCase::IgnoreCase);
}

bool IsRosterFigure(FStringView Figure, const FCyberlaneMatchSounds& Match) {
  return Match.Figures.ContainsByPredicate([Figure](FName Name) { return MatchesName(Figure, Name); });
}

FName AnnouncerOf(const cl::view::Settings& Settings) {
  for (const auto& Setting : Settings.settings) {
    if (Setting.id != "announcer") continue;
    for (const auto& Choice : Setting.choices) {
      if (Choice.selected) return CyberlaneSoundName(Choice.id);
    }
    return NAME_None;
  }
  return TEXT("robot_system");
}
}  // namespace
}  // namespace Preload

bool FCyberlaneMatchSounds::operator==(const FCyberlaneMatchSounds& Other) const {
  return OwnFigure == Other.OwnFigure && Figures == Other.Figures && AnnouncerVoice == Other.AnnouncerVoice;
}

FName CyberlaneSoundName(cl::view::Text Id) {
  if (Id.empty() || Id.size() >= NAME_SIZE || Id.find('\0') != Id.npos) return NAME_None;
  const FUTF8ToTCHAR Characters(Id.data(), static_cast<int32>(Id.size()));
  return FName(Characters.Length(), Characters.Get());
}

int32 CyberlanePreloadTier(FName Id, FName Set, const FCyberlaneMatchSounds& Match) {
  using namespace Preload;
  FNameBuilder SetBuffer;
  Set.AppendString(SetBuffer);
  const FStringView Directory = SetBuffer.ToView();
  if (Directory.Equals(TEXT("sfx/ambience"), ESearchCase::IgnoreCase)) return 0;

  FNameBuilder IdBuffer;
  Id.AppendString(IdBuffer);
  const FStringView Cue = IdBuffer.ToView();
  if (Directory.Equals(TEXT("music"), ESearchCase::IgnoreCase)) {
    if (Cue.Equals(TEXT("match_base"), ESearchCase::IgnoreCase)) return 1;
    if (Cue.Equals(TEXT("match_objective"), ESearchCase::IgnoreCase) || Cue.Equals(TEXT("match_core"), ESearchCase::IgnoreCase)) return 2;
    // match_loop and the streamed menu_theme_a and menu_theme_b are requested by the music player.
    return 0;
  }
  if (Directory.StartsWith(TEXT("sfx/"), ESearchCase::IgnoreCase)) {
    if (ContainsId(FirstTierEffects, Cue)) return 1;
    constexpr FStringView AttackPrefix = TEXT("op_atk_");
    constexpr FStringView HitPrefix = TEXT("op_hit_");
    if (Cue.StartsWith(AttackPrefix, ESearchCase::IgnoreCase)) {
      return IsRosterFigure(WithoutTake(Cue.RightChop(AttackPrefix.Len())), Match) ? 1 : 2;
    }
    if (Cue.StartsWith(HitPrefix, ESearchCase::IgnoreCase) && IsRosterFigure(Cue.RightChop(HitPrefix.Len()), Match)) return 1;
    return 2;
  }
  const FStringView Subject = FPathViews::GetCleanFilename(Directory);
  if (Directory.StartsWith(TEXT("voices/"), ESearchCase::IgnoreCase)) {
    if (MatchesName(Subject, Match.OwnFigure)) return 1;
    return IsRosterFigure(Subject, Match) ? 2 : 0;
  }
  if (Directory.StartsWith(TEXT("announcer/"), ESearchCase::IgnoreCase) && MatchesName(Subject, Match.AnnouncerVoice)) {
    return ContainsId(FirstTierEvents, WithoutTake(FPathViews::GetCleanFilename(Cue))) ? 1 : 3;
  }
  return 0;
}

void FCyberlanePreload::Build() {
  // Beside the sounds where the import writes it; in a delivery under Content/Data, which is staged as files
  // (Build/remote.sh audio copies it there).
  FString Filename = FPaths::ProjectContentDir() / TEXT("Audio/catalogue.json");
  FString Text;
  TSharedPtr<FJsonObject> Root;
  if (!FFileHelper::LoadFileToString(Text, *Filename)) {
    Filename = FPaths::ProjectContentDir() / TEXT("Data/audio/catalogue.json");
    FFileHelper::LoadFileToString(Text, *Filename);
  }
  if (Text.IsEmpty() || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) {
    UE_LOG(LogCyberlaneAudio, Warning, TEXT("No sound catalogue at %s (Build/import_audio.py writes it): the match is silent"), *Filename);
    return;
  }
  // A set's sounds are the entries whose content directory is the set's path.
  TMap<FString, FName> SetOfDirectory;
  const FCyberlaneSoundSetRegistry& Sets = CyberlaneSoundSetRegistry();
  for (FName Set : Sets.Ids()) SetOfDirectory.Add(Sets.Find(Set)->Path, Set);

  const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
  if (!Root->TryGetArrayField(TEXT("sounds"), Rows)) return;
  Catalogue.Reserve(Rows->Num());
  for (const TSharedPtr<FJsonValue>& Row : *Rows) {
    const TSharedPtr<FJsonObject>* Object = nullptr;
    FString Id, Path;
    if (!Row->TryGetObject(Object) || !(*Object)->TryGetStringField(TEXT("id"), Id) || !(*Object)->TryGetStringField(TEXT("path"), Path) ||
        Id.IsEmpty() || !FPackageName::IsValidLongPackageName(Path)) {
      Preload::WarnOnce(LoggedIds, TEXT("catalogue"), TEXT("A catalogue entry without a usable id and path is left out"));
      continue;
    }
    FCyberlaneSoundInfo Info;
    Info.Asset = FSoftObjectPath(Path + TEXT(".") + FPaths::GetCleanFilename(Path));
    if (const FName* Set = SetOfDirectory.Find(FPaths::GetPath(Path))) {
      Info.Set = *Set;
      Info.DefaultBus = Sets.Find(*Set)->DefaultBus;
    }
    // "peak" is the import's own measure and changes no gain here.
    Info.Seconds = static_cast<float>((*Object)->GetNumberField(TEXT("seconds")));
    Info.LeadSilence = static_cast<float>((*Object)->GetNumberField(TEXT("leadSilence")));
    Catalogue.Add(FName(*Id), MoveTemp(Info));
  }
  UE_LOG(LogCyberlaneAudio, Display, TEXT("Sound catalogue: %d sounds in %d sets"), Catalogue.Num(), Sets.Num());
}

bool FCyberlanePreload::IsSettled(FName Id) const {
  return LoadedSounds.Contains(Id) || !Catalogue.Contains(Id);
}

void FCyberlanePreload::Apply(const cl::view::Frame& Frame) {
  // Poll on the game thread. No completion delegate can outlive this world's preload object.
  bool bCurrentTierProgressed = false;
  for (auto It = PendingLoads.CreateIterator(); It; ++It) {
    const auto& Handle = It.Value();
    if (Handle.IsValid() && !Handle->HasLoadCompleted() && !Handle->WasCanceled()) continue;
    USoundWave* Wave = Handle.IsValid() ? Cast<USoundWave>(Handle->GetLoadedAsset()) : nullptr;
    LoadedSounds.Add(It.Key(), Wave);  // A null entry records a terminal failure.
    if (!Wave) Preload::WarnOnce(LoggedIds, It.Key(), TEXT("Could not load sound wave"));
    if (CurrentTier > 0 && CurrentTier < Preload::AllTiersDone) {
      const int32 SoundTier = CyberlanePreloadTier(It.Key(), Catalogue.FindChecked(It.Key()).Set, CurrentMatch);
      if (SoundTier != 0) ++DoneSounds;
      bCurrentTierProgressed |= SoundTier == CurrentTier;
    }
    It.RemoveCurrent();
  }

  if (Frame.players.empty()) {
    CurrentMatch.Figures.Reset();
    CurrentMatch.OwnFigure = NAME_None;
    CurrentMatch.AnnouncerVoice = NAME_None;
    CurrentTier = TotalSounds = DoneSounds = 0;
    return;
  }
  const FName Voice = Preload::AnnouncerOf(Frame.settings);
  FName OwnFigure;
  bool bChanged = CurrentTier == 0 || CurrentMatch.AnnouncerVoice != Voice || Frame.players.size() != static_cast<SIZE_T>(CurrentMatch.Figures.Num());
  CurrentMatch.AnnouncerVoice = Voice;
  CurrentMatch.Figures.SetNum(static_cast<int32>(Frame.players.size()), EAllowShrinking::No);
  int32 Index = 0;
  for (const auto& Player : Frame.players) {
    const FName Figure = CyberlaneSoundName(Player.figure);
    if (Player.relation == cl::view::Relation::Self) OwnFigure = Figure;
    bChanged |= CurrentMatch.Figures[Index] != Figure;
    CurrentMatch.Figures[Index++] = Figure;
  }
  bChanged |= CurrentMatch.OwnFigure != OwnFigure;
  CurrentMatch.OwnFigure = OwnFigure;
  if (!bChanged) {
    if (!bCurrentTierProgressed) return;
    // All sounds in the active tier were queued together. Advance after its last completion.
    for (const auto& Pending : PendingLoads) {
      if (CyberlanePreloadTier(Pending.Key, Catalogue.FindChecked(Pending.Key).Set, CurrentMatch) == CurrentTier) return;
    }
  }

  TotalSounds = DoneSounds = 0;
  CurrentTier = Preload::AllTiersDone;
  for (const auto& Row : Catalogue) {
    const int32 SoundTier = CyberlanePreloadTier(Row.Key, Row.Value.Set, CurrentMatch);
    if (SoundTier == 0) continue;
    ++TotalSounds;
    if (LoadedSounds.Contains(Row.Key)) {
      ++DoneSounds;
      continue;
    }
    CurrentTier = FMath::Min(CurrentTier, SoundTier);
  }
  if (CurrentTier == Preload::AllTiersDone) return;
  for (const auto& Row : Catalogue) {
    if (!LoadedSounds.Contains(Row.Key) && !PendingLoads.Contains(Row.Key) &&
        CyberlanePreloadTier(Row.Key, Row.Value.Set, CurrentMatch) == CurrentTier) {
      Find(Row.Key);
    }
  }
}

USoundWave* FCyberlanePreload::Find(FName Id) {
  if (const auto* Wave = LoadedSounds.Find(Id)) return Wave->Get();
  const FCyberlaneSoundInfo* Entry = Info(Id);
  if (!Entry) {
    Preload::WarnOnce(LoggedIds, Id, TEXT("Unknown sound id"));
  } else if (!PendingLoads.Contains(Id)) {
    auto Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Entry->Asset);
    PendingLoads.Add(Id, MoveTemp(Handle));
  }
  return nullptr;
}

const FCyberlaneSoundInfo* FCyberlanePreload::Info(FName Id) const {
  return Catalogue.Find(Id);
}
bool FCyberlanePreload::IsLoaded(FName Id) const {
  const auto* Wave = LoadedSounds.Find(Id);
  return Wave && Wave->Get();
}
int32 FCyberlanePreload::NumTotal() const {
  return TotalSounds;
}
int32 FCyberlanePreload::NumDone() const {
  return DoneSounds;
}
int32 FCyberlanePreload::Tier() const {
  return CurrentTier;
}
const FCyberlaneMatchSounds& FCyberlanePreload::Match() const {
  return CurrentMatch;
}

void FCyberlanePreload::AddReferencedObjects(FReferenceCollector& Collector) {
  for (auto& Sound : LoadedSounds) Collector.AddReferencedObject(Sound.Value);
}
FString FCyberlanePreload::GetReferencerName() const {
  return TEXT("FCyberlanePreload");
}
