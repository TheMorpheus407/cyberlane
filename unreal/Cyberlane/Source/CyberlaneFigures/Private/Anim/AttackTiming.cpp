#include "AttackTiming.h"

namespace {
// How far ahead of its marker an attack starts that is only known at its beat (figureAnim.ts ATTACK_LEAD).
constexpr double kAttackLead = 0.03;
// A prepared clip is adopted when its marker lies this close to the release (figureAnim.ts attack()).
constexpr double kAdoptWithin = 0.08;

/** The attack clip for the action's combo count: attack_melee, attack_melee_2, ... wrapping at what was delivered. */
FName AttackVariant(const FCyberlaneModelInfo& Model, const TCHAR* Base, int32 Combo) {
  int32 Variants = 1;
  while (Model.Clip(FName(*FString::Printf(TEXT("%s_%d"), Base, Variants + 1)))) ++Variants;
  const int32 Pick = ((Combo % Variants) + Variants) % Variants;
  return Pick == 0 ? FName(Base) : FName(*FString::Printf(TEXT("%s_%d"), Base, Pick + 1));
}

FCyberlaneAttackSync Sync(float Fire, float Hit, float LeadRanged, float LeadMelee, float Trail = 0.f) {
  FCyberlaneAttackSync S;
  S.FireMarker = Fire;
  S.HitMarker = Hit;
  S.WindupLeadRanged = LeadRanged;
  S.WindupLeadMelee = LeadMelee;
  S.TrailLead = Trail;
  return S;
}
}  // namespace

const FCyberlaneAttackSync& CyberlaneAttackSyncOf(FName Figure) {
  // Figures.md 4.9. These rows move into the figures' registrants (Operatives/<Name>.cpp) when those are written.
  static const TMap<FName, FCyberlaneAttackSync> Table = {
    {FName("afk"), Sync(0.2f, 0.25f, 0.17f, 0.21f)},
    {FName("halo"), Sync(0.2f, 0.25f, 0.2f, 0.25f, 0.085f)},
    {FName("hush"), Sync(0.20f, 0.25f, 0.20f, 0.25f, 0.10f)},
    {FName("lux"), Sync(0.2f, 0.22f, 0.200f, 0.220f, 0.105f)},
    {FName("magpie"), Sync(0.2f, 0.25f, 0.2f, 0.25f, 0.1f)},
    {FName("mvp"), Sync(0.2f, 0.25f, 0.175f, 0.25f)},
    {FName("oma"), Sync(0.20f, 0.22f, 0.175f, 0.22f)},
    {FName("opal"), Sync(0.2f, 0.25f, 0.195f, 0.215f)},
    {FName("sudo"), Sync(0.2f, 0.20f, 0.175f, 0.200f, 0.085f)},
    {FName("volty"), Sync(0.24f, 0.26f, 0.22f, 0.22f)},
  };
  static const FCyberlaneAttackSync Shared;
  const FCyberlaneAttackSync* Found = Table.Find(Figure);
  return Found ? *Found : Shared;
}

FCyberlaneAttackPlay CyberlanePlanAttack(const FCyberlaneModelInfo& Model, const FCyberlaneAttackSync& Sync, const cl::view::Action& Action,
                                         double Now, const FCyberlaneAttackPlay* Prepared) {
  FCyberlaneAttackPlay Play;
  Play.bMelee = Action.target != cl::view::kNoEntity && Action.reach <= 1.2f;
  Play.Clip = AttackVariant(Model, Play.bMelee ? TEXT("attack_melee") : TEXT("attack_ranged"), Action.combo);
  Play.Marker = Play.bMelee ? Sync.HitMarker : Sync.FireMarker;
  Play.Rate = 1.f;
  const bool bKnownAhead = Action.startedAt < Action.releaseAt - kAttackLead;
  if (Prepared && Prepared->Clip == Play.Clip && FMath::Abs(Prepared->MarkerAt - Action.releaseAt) < kAdoptWithin) {
    // The clip that already plays goes on through its marker. One that started at its beat keeps its place (its
    // marker stands 0.03 s after the release on purpose); a wind-up known ahead takes the release as its marker's
    // moment, without a jump: the clip time it has now stays, the rate carries it to the marker.
    Play = *Prepared;
    if (bKnownAhead && Now < Action.releaseAt) {
      const float Position = static_cast<float>((Now - Prepared->StartAt) * Prepared->Rate);
      if (Position < Play.Marker) {
        // StartAt is placed so that the clip time of this moment is unchanged under the new rate, also at the clamps.
        Play.Rate = FMath::Clamp(static_cast<float>((Play.Marker - Position) / (Action.releaseAt - Now)), 0.25f, 3.f);
        Play.StartAt = Now - Position / Play.Rate;
        Play.MarkerAt = Action.releaseAt;
      }
    }
    return Play;
  }
  if (!bKnownAhead) {
    // Known only at its beat: the clip starts just before its marker, the strike shows 30 ms after the beat.
    Play.MarkerAt = Action.startedAt + kAttackLead;
  } else {
    Play.MarkerAt = Action.releaseAt;
  }
  Play.StartAt = Play.MarkerAt - Play.Marker;
  return Play;
}
