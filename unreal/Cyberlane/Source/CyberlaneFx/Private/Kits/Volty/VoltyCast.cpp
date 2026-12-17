// VOLTY's Programs by shape, as stadium stunts. Line: the T-shirt cannon, one fat bolt down a marked lane.
// Cone: a fan of fizz sprayed from both mittens. Ground area: the lobbed can lands and its lid pops.
// Target: a lock line to the target and a bolt along it. Move: he rides his own fizz.
// The Program's own telegraph shows the exact area; these draw the stunt on top of it and leave the floor dark.
// A cast with bUltimate plays the self recipes of VoltySelf.h and nothing of its shape's.
// docs/unreal/modules/fx/volty.md, "VoltyCast.cpp". Browser reference: voltyFx/castFx.ts:1-140.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Volty/VoltyFizz.h"
#include "Kits/Volty/VoltySelf.h"

namespace VoltyCast {
using namespace VoltyFizz;

/** Height the lobbed can drops from, and where it is when the wind-up ends; metres. */
constexpr double LobHeight = 5.5, LobLanding = 0.5;

/** What every cast recipe reads of its beat, in the sheet's letters. */
struct FCast {
  FVector2D O, M, A, U;  // the caster on the road, the muzzle's ground point, the aim point, the aim's direction
  double Mh = 0.0;       // the muzzle's height
  double Yaw = 0.0;
  float W = 0.f;         // the wind-up, seconds

  explicit FCast(const FCyberlaneFxBeat& Beat) : O(Road(Beat.Origin)), M(Road(Beat.At)), A(Road(Beat.Aim)), Mh(HeightOf(Beat.At)), W(Beat.Windup) {
    const FAim Aim = AimOf(Beat.Dir);
    U = Aim.U;
    Yaw = Aim.Yaw;
  }
};

// The first of the beat's lengths that is set, in metres; else the default.
double FirstSet(float First, float Second, double Default) {
  return First > 0.f ? Metres(First) : Second > 0.f ? Metres(Second) : Default;
}
double LineReach(const FCyberlaneFxBeat& Beat) {
  return FMath::Max(3.0, FirstSet(Beat.Length, Beat.Radius, 8.0));
}
double LineHalfWidth(const FCyberlaneFxBeat& Beat) {
  return FMath::Max(0.3, 0.5 * FirstSet(Beat.Width, 0.f, 0.6) + 0.12);
}
double ConeReach(const FCyberlaneFxBeat& Beat) {
  return FMath::Max(2.5, FirstSet(Beat.Radius, Beat.Length, 5.0));
}
double ConeHalfAngle(const FCyberlaneFxBeat& Beat) {
  return FMath::Max(0.2, FMath::DegreesToRadians(Beat.AngleDegrees > 0.f ? Beat.AngleDegrees : 60.f) * 0.5);
}
double CircleRadius(const FCyberlaneFxBeat& Beat) {
  return FMath::Max(1.0, FirstSet(Beat.Radius, 0.f, 1.5));
}

// ---- Line ----------------------------------------------------------------------------------------------------------

// Key press: the lane marks itself out from the can's mouth, which fizzes.
void LineAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) return CyberlaneVoltySelfAnticipation(Fx, Beat);
  const FCast C(Beat);
  const double Reach = LineReach(Beat), Half = LineHalfWidth(Beat);
  Sheet(Fx, Beat.Team, C.W + 0.06f, C.O + 0.5 * Reach * C.U, 0.5 * Reach, Sheets::Lane, {.Yaw = C.Yaw, .HalfWidth = Half});
  Mark(Fx, Beat.Team, C.W + 0.05f, C.M, C.Mh + 0.2, 0.36, Marks::Bubbles, {.Rise = 0.5, .Seed = 3.f});
  Light(Fx, Spark(), C.M, C.Mh, 2.2, 1.0f, C.W + 0.08f, 0.9f * C.W, 2);
}

// Release: the bolt, the muzzle's pop, a scorch down the lane. The kickback is in his clip.
void LineRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) return CyberlaneVoltySelfRelease(Fx, Beat);
  const FCast C(Beat);
  const double Reach = LineReach(Beat), Half = LineHalfWidth(Beat);
  const FVector2D End = C.O + Reach * C.U;
  const double Height = FMath::Max(0.9, C.Mh);
  Kick(Fx, Beat, C.U, 5.5f, 120.f);
  Mark(Fx, Beat.Team, 0.24f, C.M + 0.2 * C.U, C.Mh, 0.85, Marks::Pop, {.Grow = 1.5f});
  Mark(Fx, Beat.Team, 0.5f, C.M, C.Mh + 0.1, 0.2, Marks::Tab, {.Drift = -2.2 * C.U, .Rise = 3.2});
  Bolt(Fx, Beat.Team, 0.3f, C.M, End, Height, 1.5, Bolts::Lightning, {.bTravels = true, .Intensity = 1.4f});
  Bolt(Fx, Beat.Team, 0.26f, C.M, End, Height - 0.1, 0.8, Bolts::Lightning, {.bTravels = true, .Intensity = 1.0f, .Delay = 0.05});
  Sheet(Fx, Beat.Team, 0.6f, C.O + 0.5 * Reach * C.U, 0.5 * Reach, Sheets::Lane, {.Yaw = C.Yaw, .Flag = 1.f, .HalfWidth = Half});
  for (int32 Index = 1; Index <= 3; ++Index) {
    Mark(Fx, Beat.Team, 0.55f, C.O + Reach * (Index / 3.4) * C.U, 1.0, 0.4, Marks::Bubbles,
         {.Rise = 0.8, .Seed = static_cast<float>(5 * Index), .Delay = 0.04 * Index});
  }
  Fizz(Fx, C.M, C.Mh, 0.3, 10, Beat.Team);
  Light(Fx, Spark(), C.M + 0.8 * C.U, 1.0, 3.2, 2.2f, 0.32f, 0.015f, 4);
  Light(Fx, Beat.Team, C.O + 0.6 * Reach * C.U, 0.9, 3.0, 1.6f, 0.36f, 0.02f, 3, 0.05);
}

// ---- Cone ----------------------------------------------------------------------------------------------------------

// Key press: the fan's outline opens from his hands.
void ConeAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) return CyberlaneVoltySelfAnticipation(Fx, Beat);
  const FCast C(Beat);
  Sheet(Fx, Beat.Team, C.W + 0.06f, C.O, ConeReach(Beat), Sheets::Fan, {.Yaw = C.Yaw, .Ex0 = static_cast<float>(ConeHalfAngle(Beat))});
  Light(Fx, Spark(), C.O + C.U, 1.0, 2.2, 0.9f, C.W + 0.1f, 0.8f * C.W, 2);
}

// Release: the spray races out to the arc; jets from both mittens, bubbles across the fan.
void ConeRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) return CyberlaneVoltySelfRelease(Fx, Beat);
  const FCast C(Beat);
  const double Reach = ConeReach(Beat), Half = ConeHalfAngle(Beat);
  Kick(Fx, Beat, C.U, 5.f, 110.f);
  Sheet(Fx, Beat.Team, 0.55f, C.O, Reach, Sheets::Fan, {.Yaw = C.Yaw, .Flag = 1.f, .Ex0 = static_cast<float>(Half), .Intensity = 1.25f});
  for (const double Turn : {-0.7, -0.25, 0.25, 0.7}) {
    const FVector2D D = Dir(C.Yaw + Turn * Half);
    Bolt(Fx, Beat.Team, 0.34f, C.O + 0.5 * D, C.O + 0.96 * Reach * D, 1.0, 0.9, Bolts::Fizz);
  }
  FRandomStream& Random = Fx.Random();
  for (int32 Index = 0; Index < 4; ++Index) {
    const FVector2D D = Dir(C.Yaw + (Random.FRand() - 0.5) * 2.0 * 0.8 * Half);
    const double Distance = Reach * (0.45 + 0.5 * Random.FRand());
    Mark(Fx, Beat.Team, 0.6f, C.O + Distance * D, 0.9, 0.42, Marks::Bubbles,
         {.Rise = 0.9, .Seed = static_cast<float>(3 * Index + 1), .Delay = 0.05 + 0.03 * Index});
  }
  Fizz(Fx, C.O + 0.5 * Reach * C.U, 0.8, 0.45 * Reach, 14, Beat.Team);
  Light(Fx, Spark(), C.O + 0.5 * Reach * C.U, 1.0, 3.0, 1.8f, 0.4f, 0.02f, 3);
  Light(Fx, Beat.Team, C.O + 0.9 * Reach * C.U, 0.6, 2.2, 1.1f, 0.36f, 0.04f, 2);
}

// ---- Circle --------------------------------------------------------------------------------------------------------

// Key press: the lid's outline on the spot, and the can he lobbed coming down on it over the wind-up.
void CircleAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) return CyberlaneVoltySelfAnticipation(Fx, Beat);
  const FCast C(Beat);
  const double Radius = CircleRadius(Beat);
  Sheet(Fx, Beat.Team, C.W + 0.05f, C.A, Radius, Sheets::Lid);
  // The dispatch never gives a wind-up below 0.02 s; a beat from elsewhere may.
  const float Fall = FMath::Max(C.W, 0.02f);
  Mark(Fx, Beat.Team, Fall, C.A, LobHeight, 0.42, Marks::Can, {.Rise = -(LobHeight - LobLanding) / Fall});
  Light(Fx, Spark(), C.A, 0.6, Radius + 1.0, 0.8f, C.W + 0.1f, 0.9f * C.W, 2);
}

// Release: the can lands, the lid pops, a bolt stands in the fizz.
void CircleRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) return CyberlaneVoltySelfRelease(Fx, Beat);
  const FCast C(Beat);
  const double Radius = CircleRadius(Beat);
  Kick(Fx, Beat, C.U, 5.5f, 120.f);
  Sheet(Fx, Beat.Team, 0.6f, C.A, 1.08 * Radius, Sheets::Lid, {.Flag = 1.f, .Intensity = 1.3f});
  StandingBolt(Fx, Beat.Team, 0.26f, C.A, 0.1, 3.4, 1.3, Bolts::Lightning);
  Mark(Fx, Beat.Team, 0.28f, C.A, 0.9, 0.75 * Radius, Marks::Pop, {.Grow = 1.5f});
  for (int32 Index = 0; Index < 3; ++Index) {
    const double Angle = Index * UE_DOUBLE_TWO_PI / 3.0 + 0.5;
    Mark(Fx, Beat.Team, 0.7f, C.A + 0.5 * Radius * FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)), 0.7, 0.45, Marks::Bubbles,
         {.Rise = 1.1, .Seed = static_cast<float>(2 * Index + 4), .Delay = 0.06});
  }
  Fizz(Fx, C.A, 0.4, 0.8 * Radius, 16, Beat.Team, 2.2f);
  Flare(Fx, C.A, 0.9, 1.4, 0.12f, 2.4f);
  Light(Fx, Spark(), C.A, 0.9, Radius + 2.2, 2.4f, 0.42f, 0.015f, 4);
  Light(Fx, Beat.Team, C.A, 0.3, Radius + 1.4, 1.3f, 0.5f, 0.03f, 3);
}

// ---- Target --------------------------------------------------------------------------------------------------------

// Key press: the lock line from the can to the target and a small lid under it.
void TargetAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) return CyberlaneVoltySelfAnticipation(Fx, Beat);
  const FCast C(Beat);
  Bolt(Fx, Beat.Team, C.W + 0.04f, C.M, C.A, 1.05, 0.5, Bolts::Lock);
  Sheet(Fx, Beat.Team, C.W + 0.05f, C.A, 0.95, Sheets::Lid);
}

// Release: the bolt along the lock line, the pop on the target, and his bolt sticker over it.
void TargetRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) return CyberlaneVoltySelfRelease(Fx, Beat);
  const FCast C(Beat);
  Kick(Fx, Beat, C.U, 3.5f, 100.f);
  Bolt(Fx, Beat.Team, 0.22f, C.M, C.A, 1.1, 1.0, Bolts::Lightning, {.bTravels = true, .Intensity = 1.35f});
  Mark(Fx, Beat.Team, 0.26f, C.A, 1.15, 0.7, Marks::Pop, {.Grow = 1.5f});
  Mark(Fx, Beat.Team, 0.7f, C.A, 2.35, 0.34, Marks::Bolt, {.Rise = 0.35, .Delay = 0.1});
  Sheet(Fx, Beat.Team, 0.4f, C.A, 1.2, Sheets::Shock);
  Zap(Fx, C.A, 1.1, C.U, 16, Beat.Team);
  Light(Fx, Spark(), C.A, 1.1, 3.0, 2.0f, 0.34f, 0.015f, 4);
}

// ---- Move ----------------------------------------------------------------------------------------------------------

// Key press: the can goes off behind him and a shock stands where he stood, at the moment he launches (the end of
// the wind-up); only the kick comes at once.
void MoveAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) return CyberlaneVoltySelfAnticipation(Fx, Beat);
  const FCast C(Beat);
  const double Travel = Metres(Beat.DashLength), Launch = C.W;
  Kick(Fx, Beat, C.U, 3.5f, 100.f);
  Sheet(Fx, Beat.Team, 0.4f, C.O, 1.2, Sheets::Shock, {.Delay = Launch});
  Mark(Fx, Beat.Team, 0.22f, C.O - 0.3 * C.U, 0.8, 0.55, Marks::Pop, {.Grow = 1.4f, .Delay = Launch});
  Bolt(Fx, Beat.Team, 0.5f, C.O - 0.4 * C.U, C.O + 0.9 * Travel * C.U, 0.5, 1.3, Bolts::Fizz, {.Delay = Launch});
  Light(Fx, Spark(), C.O, 0.7, 2.6, 1.5f, 0.3f, 0.015f, 3, Launch);
}

// Release (he is under way): bubbles hang where he went.
void MoveRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) return CyberlaneVoltySelfRelease(Fx, Beat);
  const FCast C(Beat);
  Fizz(Fx, C.O, 0.7, 0.5, 8, Beat.Team);
  Mark(Fx, Beat.Team, 0.6f, C.O, 0.9, 0.45, Marks::Bubbles, {.Rise = 0.8, .Seed = 9.f});
}

// Every 0.03 s while he moves at dash speed: fizz shed along the way. The crest leads, so nothing is drawn ahead.
void Dash(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (!Beat.bEmit) return;
  const FVector2D X = Road(Beat.At), U = AimOf(Beat.Dir).U;
  Fizz(Fx, X - 0.5 * U, 0.7, 0.25, 3, Beat.Team, 1.0f);
  Mark(Fx, Beat.Team, 0.4f, X - 0.7 * U, 0.8, 0.3, Marks::Bubbles, {.Seed = static_cast<float>(FMath::FloorToInt64(Fx.Clock() * 30.0) % 17)});
}
}  // namespace VoltyCast

CYBERLANE_REGISTER(Ability, VoltyCast) {
  static const FName Kit(TEXT("volty"));
  Registry.Add(TEXT("volty.castLineAnticipation"), FCyberlaneAbilityEntry{Kit, &VoltyCast::LineAnticipation});
  Registry.Add(TEXT("volty.castLineRelease"), FCyberlaneAbilityEntry{Kit, &VoltyCast::LineRelease});
  Registry.Add(TEXT("volty.castConeAnticipation"), FCyberlaneAbilityEntry{Kit, &VoltyCast::ConeAnticipation});
  Registry.Add(TEXT("volty.castConeRelease"), FCyberlaneAbilityEntry{Kit, &VoltyCast::ConeRelease});
  Registry.Add(TEXT("volty.castCircleAnticipation"), FCyberlaneAbilityEntry{Kit, &VoltyCast::CircleAnticipation});
  Registry.Add(TEXT("volty.castCircleRelease"), FCyberlaneAbilityEntry{Kit, &VoltyCast::CircleRelease});
  Registry.Add(TEXT("volty.castTargetAnticipation"), FCyberlaneAbilityEntry{Kit, &VoltyCast::TargetAnticipation});
  Registry.Add(TEXT("volty.castTargetRelease"), FCyberlaneAbilityEntry{Kit, &VoltyCast::TargetRelease});
  Registry.Add(TEXT("volty.castMoveAnticipation"), FCyberlaneAbilityEntry{Kit, &VoltyCast::MoveAnticipation});
  Registry.Add(TEXT("volty.castMoveRelease"), FCyberlaneAbilityEntry{Kit, &VoltyCast::MoveRelease});
  Registry.Add(TEXT("volty.dash"), FCyberlaneAbilityEntry{Kit, &VoltyCast::Dash});
}
