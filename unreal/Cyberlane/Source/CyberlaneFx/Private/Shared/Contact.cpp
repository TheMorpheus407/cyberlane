// What every damage shows at the struck body, whoever dealt it: a glow and a spray of splinters at the contact
// point, and for a Wrecker's mace a dust ring. docs/unreal/modules/fx/shared.md, "Contact.cpp"; Fx.md 7.1
// (`shared.contact`, `shared.strike`).
// The struck body's own answer (rim light, shove, the held pose of a heavy hit) is drawn by Figures
// (Anim/HitReaction, from the same view::Damage): this file draws none of it, so that it has one owner.
// Browser reference: combatFeedback.ts:16-57, hitFeedbackModel.ts:4-47, vfx.ts:94-100, 139-143, 182-184,
// maceContact.ts, dashContact.ts:8-11.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"
#include "Shared/Particles.h"

namespace CyberlaneFxContact {
namespace view = cl::view;
using CyberlaneFxRead::Metres;

const FName Glow(TEXT("shared:particleGlow")), Splinters(TEXT("shared:particleSplinters")), Pressure(TEXT("shared:particlePressure")),
    Streak(TEXT("shared:particleStreak"));

/** What a contact needs of the struck body. */
struct FStruck {
  FVector Feet = FVector::ZeroVector;
  double Radius = 0.5;  // metres
  double Height = 1.16; // of the contact point, metres
  float MaxIntegrity = 0.f;
  bool bArmoured = false;  // a structure, a Wrecker, a large neutral: the contact sits on its hull
};

// The struck body from the frame; a body that left the frame with this hit is taken from the beat (its place, and
// the dispatch's height for it).
FStruck StruckBy(const view::Frame& Frame, const FCyberlaneFxBeat& Beat, const view::Damage& Hit) {
  FStruck Struck;
  Struck.Feet = CyberlaneFxRead::Point(Hit.pos);
  Struck.Height = Beat.At.Z / Metres(1.0);
  if (const view::Entity* E = Frame.find(Hit.target)) {
    const bool bWrecker = E->subtype == "wrecker";
    Struck.Radius = E->radius;
    Struck.MaxIntegrity = E->maxIntegrity;
    Struck.Height = bWrecker ? 2.05 : E->kind == view::EntityKind::Operative ? 1.16 : FMath::Max(0.5, 0.95 * E->radius);
    Struck.bArmoured = bWrecker || (E->kind == view::EntityKind::Neutral && E->radius >= 1.25f);
  } else if (const view::Structure* S = CyberlaneFxRead::FindStructure(Frame, Hit.target)) {
    Struck.Radius = S->radius;
    Struck.MaxIntegrity = S->maxIntegrity;
    Struck.Height = 2.8;
    Struck.bArmoured = true;
  }
  return Struck;
}

/** The contacts of hits that concern the viewer less, counted while they run: at most 8 observed and 5 ambient at once. */
struct FRunning {
  TArray<double, TInlineAllocator<16>> Ends;

  bool Admit(view::Damage::Priority Priority, double Now, float Life) {
    using EPriority = view::Damage::Priority;
    if (Priority == EPriority::Personal || Priority == EPriority::Danger) return true;
    Ends.RemoveAllSwap([Now](double End) { return End <= Now; }, EAllowShrinking::No);
    if (Ends.Num() >= (Priority == EPriority::Observed ? 8 : 5)) return false;
    Ends.Add(Now + Life);
    return true;
  }
};

void SharedContact(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const view::Event* Event = CyberlaneFxEvent(Beat);
  const view::Damage* Hit = Event ? std::get_if<view::Damage>(&Event->beat) : nullptr;
  if (!Hit || Hit->amount + Hit->absorbed <= 0.f) return;
  const view::Frame& Frame = CyberlaneFxFrame();
  const FStruck Struck = StruckBy(Frame, Beat, *Hit);

  // The scale of a hit (hitScale).
  using EPriority = view::Damage::Priority;
  const float Fraction = FMath::Min(1.f, (Hit->amount + Hit->absorbed) / FMath::Max(1.f, Struck.MaxIntegrity));
  const float Strength = FMath::Sqrt(FMath::Min(1.f, Fraction / 0.30f));
  const float Attention = Hit->priority == EPriority::Ambient ? 0.40f : Hit->priority == EPriority::Observed ? 0.73f : 1.f;
  const double Size = (0.54 + 0.84 * Strength) * Attention;
  const float Life = Hit->heavy ? 0.29f : 0.12f + 0.09f * Strength;

  // The direction; a hit without a seen attacker has none: its splinters point along (0, 1) and it counts as
  // delivered on the target.
  const bool bDirected = Hit->attacker != view::kNoEntity && !Beat.Dir.IsNearlyZero();
  const FVector Dir = bDirected ? Beat.Dir.GetSafeNormal2D(UE_SMALL_NUMBER, FVector(0.0, 1.0, 0.0)) : FVector(0.0, 1.0, 0.0);
  const bool bProgram = Hit->sourceKind == view::SourceKind::Program;
  const bool bArea = bDirected && bProgram && (Hit->shape == view::AimShape::Circle || Hit->shape == view::AimShape::Nova || Hit->shape == view::AimShape::Cone);
  const double Standoff = bArea && !Struck.bArmoured ? 0.0 : 0.84 * Struck.Radius;
  FVector At = Struck.Feet - (bDirected ? Dir : FVector::ZeroVector) * Metres(Standoff) + FVector(0.0, 0.0, Metres(Struck.Height));

  // A Wrecker's mace: the contact is the mace's face (maceContact.ts), and the road answers with a dust ring.
  const view::Entity* Attacker = Frame.find(Hit->attacker);
  const bool bMace = Attacker && Attacker->subtype == "wrecker" && (Hit->sourceKind == view::SourceKind::Neutral || Hit->sourceKind == view::SourceKind::Drone);
  if (bMace) {
    const double Scale = Attacker->kind == view::EntityKind::Neutral ? 1.3 : 1.0;
    const double Reach = 2.723 * Scale;  // hypot(0.81, 2.60): the mace's face from the Wrecker's middle
    const FVector From = CyberlaneFxRead::Point(Attacker->pos);
    const double Step = FMath::Clamp(FVector::Dist2D(From, Struck.Feet) / Metres(1.0) - 0.35 * Struck.Radius - Reach, -0.85, 0.85);
    At = From + Dir * Metres(Reach + Step) + FVector(0.0, 0.0, Metres(1.41 * Scale));
  }

  using CyberlaneFxParticles::FPiece;
  if (Fx.MatchPart<FRunning>().Admit(Hit->priority, Beat.Now, Life)) {
    static const FLinearColor ShieldBlue = CyberlaneFxRead::Hex(TEXT("94ddff"));
    FPiece Flash;
    Flash.Pool = Glow;
    Flash.At = At;
    Flash.Size = (Struck.bArmoured ? 0.4 : 0.3) * Size;
    Flash.Colour = Hit->absorbed > 0.f ? ShieldBlue : Beat.Team;
    Flash.Alpha = Attention;
    Flash.Life = 0.055f;
    CyberlaneFxParticles::Billboard(Fx, Flash);

    FPiece Spray;
    Spray.Pool = Splinters;
    Spray.At = At + Dir * Metres(0.74 * Size);
    Spray.Size = Size;
    Spray.Tall = 0.70 * Size;
    Spray.Colour = Beat.Team;
    Spray.Alpha = Attention;
    Spray.Life = FMath::Min(Life, 0.13f);
    CyberlaneFxParticles::Along(Fx, Spray, Dir);

    // Free: a hit that concerns the viewer throws its colour on the road and on the bodies beside it.
    if (Attention >= 1.f) Fx.LightBurst(Beat.Now, At, Flash.Colour, Metres(1.6 + 1.2 * Strength), 0.35f + 0.45f * Strength, Life, 0.012f, 0);
  }
  if (bMace) {
    static const FLinearColor DustColour = CyberlaneFxRead::Hex(TEXT("ddb182"));
    FPiece Dust;
    Dust.Pool = Pressure;
    Dust.At = Struck.Feet - Dir * Metres(Struck.Radius) + FVector(0.0, 0.0, Metres(CyberlaneFxParticles::GroundHeightMetres));
    Dust.Size = 0.98;
    Dust.Colour = DustColour;
    Dust.Alpha = 0.68f;
    Dust.Life = 0.24f;
    CyberlaneFxParticles::Ground(Fx, Dust);
  }
}

/** A strike streak in flight: redrawn every frame from the caster's muzzle to the target. */
struct FStrike {
  FVector Muzzle = FVector::ZeroVector, Dir = FVector::ZeroVector;
  FLinearColor Team = FLinearColor::White;
  double Start = 0.0, Delay = 0.0, Reach = 0.0, LeastLength = 0.0;  // seconds, metres
  int32 Tag = 0;
};

struct FStrikes {
  int32 NextTag = 0;
};

void DrawStrike(FCyberlaneFxRuntime& Fx, const FStrike& Strike) {
  const double Progress = (Fx.Clock() - Strike.Start) / Strike.Delay;
  if (Progress >= 1.0 || Progress < 0.0) return;
  const double Travelled = Strike.Reach * Progress;
  const double Half = 0.5 * FMath::Clamp(Travelled, Strike.LeastLength, 1.65);
  CyberlaneFxParticles::FPiece Piece;
  Piece.Pool = Streak;
  Piece.At = Strike.Muzzle + Strike.Dir * Metres(Travelled - Half);
  Piece.At.Z = FMath::Lerp(Strike.Muzzle.Z, Metres(1.16), Progress);
  Piece.Size = Half;
  Piece.Tall = 0.13;
  Piece.Colour = Strike.Team;
  Piece.Life = 0.06f;
  Piece.Tag = Strike.Tag;
  CyberlaneFxParticles::Along(Fx, Piece, Strike.Dir);
  Fx.Schedule(Fx.Clock(), [Strike](FCyberlaneFxRuntime& Next) { DrawStrike(Next, Strike); });
}

// The streak of a Program that strikes its target directly: it flies from the caster's muzzle while the damage
// waits, min(0.18 s, distance / 44 m/s). The beat: Origin the muzzle, At the target, Source the caster.
void SharedStrike(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const view::Event* Event = CyberlaneFxEvent(Beat);
  const view::Damage* Hit = Event ? std::get_if<view::Damage>(&Event->beat) : nullptr;
  if (!Hit || Hit->lethal) return;
  const view::Frame& Frame = CyberlaneFxFrame();
  const FStruck Struck = StruckBy(Frame, Beat, *Hit);
  const FVector Way = Beat.At - Beat.Origin;
  const double Distance = Way.Size2D() / Metres(1.0);
  if (Distance <= 0.0) return;
  const view::Entity* Caster = Frame.find(Beat.Source);
  const bool bOma = Caster && Caster->subtype == "oma";
  FStrike Strike;
  Strike.Muzzle = Beat.Origin;
  Strike.Dir = Way.GetSafeNormal2D();
  Strike.Team = Beat.Team;
  Strike.Start = Beat.Now;
  Strike.Delay = FMath::Max(0.001, FMath::Min(0.18, Distance / 44.0));
  Strike.Reach = bOma ? FMath::Max(0.32, Distance - 0.65 * Struck.Radius) : FMath::Max(0.0, Distance - 0.84 * Struck.Radius);
  Strike.LeastLength = bOma ? 0.35 : 0.0;
  int32& NextTag = Fx.MatchPart<FStrikes>().NextTag;
  NextTag = NextTag == MAX_int32 ? 1 : NextTag + 1;
  Strike.Tag = NextTag;
  DrawStrike(Fx, Strike);
}
}  // namespace CyberlaneFxContact

CYBERLANE_REGISTER(Ability, SharedContact) {
  Registry.Add(TEXT("shared.contact"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxContact::SharedContact});
  Registry.Add(TEXT("shared.strike"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxContact::SharedStrike});
}
