// VOLTY's shots in flight, his Programs' contacts, his reactions and his Uplink.
// Uplink: the bolt-on-a-tile emblem under him fills like a battery while he shakes the can; when it is full the
// can blows and carries him up on a jet of fizz. He arrives the same way down, with a bounce.
// docs/unreal/modules/fx/volty.md, "VoltyState.cpp". Browser reference: voltyFx/stateFx.ts:1-122, voltyKit.ts:53-70.
// No `volty.uplinkStart`: the browser flashed the break's red emblem when a channel began; Fx.md 9 rules that out.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Volty/VoltyFizz.h"

namespace VoltyState {
using namespace VoltyFizz;

/** Wide enough that the tile's outline stands outside his team ring instead of under it; metres. */
constexpr double EmblemRadius = 2.5;
/** A channel and a shot are redrawn every frame; their parts leave this long after the last frame that drew them. */
constexpr float Hold = 0.1f;

// A Program shot in flight, every frame it is seen: a jagged tail back toward where it was first seen.
void Projectile(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D X = Road(Beat.At), U = AimOf(Beat.Dir).U;
  const double H = HeightOf(Beat.At);
  const double Length = FMath::Clamp(FVector2D::Distance(X, Road(Beat.Origin)), 0.5, 3.2);
  const int32 Held = Tag(EHeld::Shot, Beat.Id);
  Bolt(Fx, Beat.Team, Hold, X - Length * U, X + 0.3 * U, H, 0.8, Bolts::Lightning, {.Intensity = 1.3f, .Tag = Held});
  HeldLight(Fx, Held, X, H, 2.4, 1.1f, Hold, 2);
  if (Beat.bShed) Fizz(Fx, X - 0.4 * U, H, 0.15, 2, Beat.Team, 0.8f);
}

// Per-target contact of one of his Programs.
void ProgramHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D U = AimOf(Beat.Dir).U, T = Road(Beat.At);
  const double Th = HeightOf(Beat.At);
  const bool bUltimate = Beat.bUltimate;
  const double Scale = bUltimate ? 1.4 : 1.1;
  Mark(Fx, Beat.Team, 0.28f, T - 0.3 * U, Th + 0.05, 0.6 * Scale, Marks::Pop, {.Grow = 1.6f});
  Mark(Fx, Beat.Team, 0.6f, T, Th + 0.4, 0.42, Marks::Bubbles, {.Rise = 1.0, .Seed = static_cast<float>(Beat.Target)});
  Flare(Fx, T - 0.3 * U, Th, 1.2 * Scale, 0.12f, 2.3f);
  Zap(Fx, T, Th, U, bUltimate ? 22 : 14, Beat.Team, 10.f);
  Light(Fx, Spark(), T, Th, 3.0, bUltimate ? 2.2f : 1.6f, 0.34f, 0.015f, 4);
  Knock(Fx, Beat.Target, U, {.Slide = bUltimate ? 0.3 : 0.2, .Tilt = 0.16f, .Life = 0.3f, .HitStop = bUltimate ? 0.055f : 0.044f});
}

// He is hit: a squeak. A small pop on the side the hit came from, in the attacker's colour; the suit takes the rest.
void TakeHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D U = AimOf(Beat.Dir).U, S = Road(Beat.At);
  const double Sh = HeightOf(Beat.At);
  const FLinearColor& Attacker = Beat.Team;
  Mark(Fx, Attacker, Beat.bHeavy ? 0.26f : 0.2f, S - 0.45 * U, Sh + 0.2, Beat.bHeavy ? 0.5 : 0.36, Marks::Pop, {.Grow = 1.4f, .Intensity = 1.0f});
  if (Beat.bHeavy) Fizz(Fx, S, Sh, 0.3, 5, Attacker, 1.4f);
}

// A kill: the full emblem stamped on the road where the victim fell, and two bolt stickers (his two squeaks).
void Kill(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D V = Road(Beat.At);
  Sheet(Fx, Beat.Team, 1.5f, V, EmblemRadius, Sheets::Emblem, {.Ex0 = Sheets::EmblemFull, .Intensity = 1.3f});
  Mark(Fx, Beat.Team, 0.7f, V - FVector2D(0.35, 0.0), 2.3, 0.36, Marks::Bolt, {.Rise = 0.5});
  Mark(Fx, Beat.Team, 0.7f, V + FVector2D(0.35, 0.0), 2.5, 0.36, Marks::Bolt, {.Rise = 0.5, .Delay = 0.16});
  Fizz(Fx, V, 0.5, 0.9, 14, Beat.Team, 2.0f);
  Light(Fx, Spark(), V, 0.8, 3.4, 1.8f, 0.7f, 0.03f, 3);
}

// His death: the emblem drains while the suit deflates; a few last bubbles 0.3 s on.
void Death(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D S = Road(Beat.At);
  Sheet(Fx, Beat.Team, 1.9f, S, EmblemRadius, Sheets::Emblem, {.Ex0 = Sheets::EmblemDrains, .Intensity = 0.85f});
  Mark(Fx, Beat.Team, 1.1f, S, 0.8, 0.5, Marks::Bubbles, {.Rise = 0.7, .Seed = 31.f, .Delay = 0.3});
  Light(Fx, Beat.Team, S, 0.8, 3.0, 1.2f, 0.9f, 0.05f, 3);
}

// One frame of a running channel: the emblem charging to the channel's progress, his bolt held over him, fizz
// leaking from the can he is shaking (without the socket it rises from his belly).
void UplinkChannel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  static const FName CanSocket(TEXT("socket_hand_r"));
  const FVector2D C = Road(Beat.At);
  const float P = Beat.Progress, An = Beat.Anticipation;
  const int32 Unit = Beat.Source;
  Sheet(Fx, Beat.Team, Hold, C, EmblemRadius, Sheets::Emblem,
        {.Ex0 = Sheets::EmblemCharges, .Ex2 = P, .Intensity = 1.0f + 0.35f * An, .Tag = Tag(EHeld::Uplink, Unit)});
  HeldMark(Fx, Beat.Team, C, 2.7 + 0.25 * P, 0.2 + 0.2 * P + 0.1 * An, Marks::Bolt, Tag(EHeld::UplinkBolt, Unit), 0.9f + 0.5f * P);
  if (Beat.bMote) {
    FVector Can;
    const bool bHasCan = Fx.Socket(Beat.Source, CanSocket, Can);
    Fizz(Fx, bHasCan ? Road(Can) : C, bHasCan ? HeightOf(Can) : 0.9, 0.2 + 0.2 * P, 1 + FMath::RoundToInt32(2.f * P + 2.f * An), Beat.Team, 1.6f + 1.6f * P);
  }
  HeldLight(Fx, Tag(EHeld::Uplink, Unit), C, 1.1, 2.8, 0.35f + 0.75f * P + 0.5f * An, Hold, 2);
}

// The can blows: a jet from the road up past him, the lid's shock under it.
void UplinkDepart(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D C = Road(Beat.At);
  StandingBolt(Fx, Beat.Team, 0.5f, C, 0.1, 7.5, 1.5, Bolts::Fizz);
  StandingBolt(Fx, Beat.Team, 0.3f, C, 0.1, 7.5, 1.1, Bolts::Lightning, true);
  Sheet(Fx, Beat.Team, 0.6f, C, 1.2 * EmblemRadius, Sheets::Lid, {.Flag = 1.f, .Intensity = 1.3f});
  Mark(Fx, Beat.Team, 0.3f, C, 0.8, 1.0, Marks::Pop, {.Grow = 1.5f});
  Mark(Fx, Beat.Team, 0.6f, C, 1.4, 0.2, Marks::Tab, {.Drift = FVector2D(1.4, 0.6), .Rise = 3.4});
  Fizz(Fx, C, 0.4, 0.7, 22, Beat.Team, 3.2f);
  Flare(Fx, C, 1.1, 1.6, 0.14f, 2.6f);
  Light(Fx, Spark(), C, 1.4, 4.2, 2.6f, 0.5f, 0.015f, 5);
}

// He comes down on the pad (after an Uplink, and on re-entry): the jet first, then the bounce.
void UplinkArrive(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D C = Road(Beat.At);
  StandingBolt(Fx, Beat.Team, 0.3f, C, 0.1, 7.0, 1.2, Bolts::Lightning);
  Sheet(Fx, Beat.Team, 0.5f, C, 1.15 * EmblemRadius, Sheets::Shock, {.Delay = 0.08});
  Sheet(Fx, Beat.Team, 1.3f, C, EmblemRadius, Sheets::Emblem, {.Ex0 = Sheets::EmblemRefills, .Intensity = 1.15f, .Delay = 0.1});
  Mark(Fx, Beat.Team, 0.3f, C, 0.7, 0.9, Marks::Pop, {.Grow = 1.5f, .Delay = 0.08});
  Mark(Fx, Beat.Team, 0.8f, C, 1.0, 0.5, Marks::Bubbles, {.Rise = 1.2, .Seed = 41.f, .Delay = 0.12});
  Fizz(Fx, C, 0.3, 0.8, 16, Beat.Team, 2.4f, 0.08);
  Light(Fx, Spark(), C, 1.2, 3.8, 2.2f, 0.5f, 0.02f, 4);
}

// The channel is broken: the can goes flat. The emblem empties in red, in place of the team colour.
void UplinkBreak(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D C = Road(Beat.At);
  Sheet(Fx, BreakRed(), 0.9f, C, EmblemRadius, Sheets::Emblem, {.Ex0 = Sheets::EmblemDrains, .Intensity = 1.0f});
  Mark(Fx, BreakRed(), 0.3f, C, 1.2, 0.6, Marks::Pop, {.Grow = 1.3f, .Intensity = 0.9f});
  Bolt(Fx, BreakRed(), 0.2f, C - FVector2D(0.6, 0.0), C + FVector2D(0.6, 0.0), 1.2, 0.5, Bolts::Lock);
}
}  // namespace VoltyState

CYBERLANE_REGISTER(Ability, VoltyState) {
  static const FName Kit(TEXT("volty"));
  Registry.Add(TEXT("volty.projectile"), FCyberlaneAbilityEntry{Kit, &VoltyState::Projectile});
  Registry.Add(TEXT("volty.programHit"), FCyberlaneAbilityEntry{Kit, &VoltyState::ProgramHit});
  Registry.Add(TEXT("volty.takeHit"), FCyberlaneAbilityEntry{Kit, &VoltyState::TakeHit});
  Registry.Add(TEXT("volty.kill"), FCyberlaneAbilityEntry{Kit, &VoltyState::Kill});
  Registry.Add(TEXT("volty.death"), FCyberlaneAbilityEntry{Kit, &VoltyState::Death});
  // His re-entry is the arrival's recipe (the shared respawn column draws with it: the kit replaces nothing).
  Registry.Add(TEXT("volty.respawn"), FCyberlaneAbilityEntry{Kit, &VoltyState::UplinkArrive});
  Registry.Add(TEXT("volty.uplinkChannel"), FCyberlaneAbilityEntry{Kit, &VoltyState::UplinkChannel});
  Registry.Add(TEXT("volty.uplinkBreak"), FCyberlaneAbilityEntry{Kit, &VoltyState::UplinkBreak});
  Registry.Add(TEXT("volty.uplinkDepart"), FCyberlaneAbilityEntry{Kit, &VoltyState::UplinkDepart});
  Registry.Add(TEXT("volty.uplinkArrive"), FCyberlaneAbilityEntry{Kit, &VoltyState::UplinkArrive});
}
