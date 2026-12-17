// AFK's basic attack beats from docs/unreal/modules/fx/afk.md, section AfkBasicAttack.cpp.
// Browser reference: afkFx/basicAttack.ts (1–156). AfkPalette owns the common key chips and tags.
#include "AfkPalette.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneFxSparks.h"

namespace {
using namespace CyberlaneAfk;

constexpr float Cm = 100.f;
constexpr float MillisecondsPerSecond = 1000.f;
constexpr float SwatReach = 1.05f;
constexpr float MuzzleHeight = 1.86f;
constexpr double QuarterTurn = UE_DOUBLE_PI / 2;
const FLinearColor CoreWhite(FColor::FromHex(TEXT("#fff3e2")));
const FName Plates(TEXT("afk:plates"));
const FName Rails(TEXT("afk:rails"));
const FName Pixels(TEXT("afk:pixels"));
const FName Keycaps(TEXT("afk:keycaps"));

struct FAim {
  explicit FAim(const FVector& Dir) : U(FVector2D(Dir).GetSafeNormal()), Right(U.Y, -U.X), Yaw(FMath::Atan2(U.X, U.Y)) {}
  FVector2D U;
  FVector2D Right;
  double Yaw;

  FVector Along(double Metres) const { return FVector(U * (Metres * Cm), 0); }
};

FVector AtHeight(FVector2D Ground, double Metres) {
  return FVector(Ground, Metres * Cm);
}
FVector FlatScale(double Half) {
  return FVector(Half, Half, 1) * Cm;
}

FCyberlaneFxMesh Piece(const FCyberlaneFxBeat& B, FName Pool, float Mode, FVector At, float Life, double Yaw, double Pitch, FVector Scale,
                       float Intensity, FVector4f Extra) {
  FCyberlaneFxMesh M;
  M.Pool = Pool;
  M.Mode = Mode;
  M.Team = B.Team;
  M.Accent = Brick;
  M.At = At;
  M.Life = Life;
  // MeshPools rotates around world Z then local X. Positive sheet pitch tips local +Y down.
  M.Rot = FRotator(-FMath::RadiansToDegrees(Pitch), -FMath::RadiansToDegrees(Yaw), 0);
  M.Scale0 = Scale;
  M.Intensity = Intensity;
  M.Extra = Extra;
  return M;
}

void GrowingRing(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B, FVector At, float Life, double Yaw, double Pitch, double Start, double End,
                 float Intensity, FVector4f Extra) {
  auto Ring = Piece(B, Plates, PlateSquareRing, At, Life, Yaw, Pitch, FlatScale(Start), Intensity, Extra);
  Ring.Scale1 = FlatScale(End);
  Ring.Ease = 3.f;
  Fx.Emit(Ring);
}

void Rail(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B, FVector At, float Mode, float Life, double Yaw, double Pitch, double Width,
          double Length, float Intensity, float Pulse, float Scroll, float Phase) {
  // The material measures length in metres. The transform stretches the unit rail along local +Y in cm.
  const auto M = Piece(B, Rails, Mode, At, Life, Yaw, Pitch, FVector(Width, Length, Width) * Cm, Intensity, FVector4f(Length, Pulse, Scroll, Phase));
  Fx.Emit(M);
}

void Push(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B, cl::view::EntityId Unit, FVector2D Dir, float Slide, float Tilt, float Life,
          float Attack = 0.25f) {
  Fx.Push(Unit, B.Now, {Dir, Slide * Cm, 0.f, Tilt, Life, Attack});
}

bool IsFinisher(int32 Combo) {
  return Combo % 3 == 2;
}

void BasicPrep(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  const float P = FMath::Clamp(B.Progress, 0.f, 1.f);
  auto Ring = Piece(B, Plates, PlateSquareRing, B.At, 0.09f, 0, CameraTilt, FlatScale(0.34 - 0.16 * P), 1.2f + 0.6f * P, FVector4f(3, 0, 0, 0));
  Ring.Tag = PrepTagBase + B.Source;
  Fx.Emit(Ring);
  Fx.LightHold(Ring.Tag, B.At, B.Team, 2.0f * Cm, 0.6f * P, 0.08f, 1);
}

void BasicWindup(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  if (!B.bMelee) return;
  const FAim Aim(B.Dir);
  const float Lead = FMath::Max(0.02, B.Until - B.Now);
  const float Life = Lead + 0.3f;
  Push(Fx, B, B.Source, -Aim.U, 0.07f, 0.1f, Life, Lead / Life);
}

void BasicRangedRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  const FAim Aim(B.Dir);
  const bool bFinisher = IsFinisher(B.Combo);
  const float Size = bFinisher ? 1.35f : 1.f;
  Push(Fx, B, B.Source, -Aim.U, bFinisher ? 0.08f : 0.04f, bFinisher ? 0.07f : 0.035f, 0.2f);
  Fx.Kick(B.Source, -Aim.U, bFinisher ? 5 : 3, 90);

  struct FMuzzleRing {
    float Start, End, Life;
  };
  constexpr FMuzzleRing Rings[] = {{0.1f, 0.4f, 0.13f}, {0.06f, 0.24f, 0.18f}};
  for (const FMuzzleRing& Ring : Rings) {
    GrowingRing(Fx, B, B.At + Aim.Along(0.08), Ring.Life, Aim.Yaw, QuarterTurn, Ring.Start * Size, Ring.End * Size, 2.0f, FVector4f(3, 0, 0, 1));
  }
  Rail(Fx, B, B.At, RailDotted, 0.12f, Aim.Yaw, 0.1, 0.11 * Size, 1.9 * Size, 1.7f, 0.3f, 30, 0);
  Fx.StarFlare(B.At + Aim.Along(0.1), CoreWhite, (bFinisher ? 0.6f : 0.42f) * Cm, 0.1f, 2.0f);

  FCyberlaneSparkSpec Key;
  Key.Kind = ECyberlaneSpark::Diamond;
  Key.Origin = B.At - Aim.Along(0.2);
  Key.Velocity = FVector(Aim.Right * 2.2 - Aim.U * 0.6, 2.6) * Cm;
  Key.Colour = KeyWhite;
  Key.Size = 0.11f * Cm;
  Key.Life = 0.55f;
  Key.Hdr = 1.5f;
  Key.Gravity = 10.f * Cm;
  Key.Drag = 0.6f;
  Key.Spin = 16.f;
  Fx.Sparks().Emit(Key);
  Fx.LightBurst(B.Now, B.At + Aim.Along(0.3), B.Team, 2.4f * Cm, bFinisher ? 1.7f : 1.3f, 0.16f, 0.01f, 3);
  Fx.LightBurst(B.Now, AtHeight(FVector2D(B.Origin), 0.5) + Aim.Along(0.9), Brick, 1.8f * Cm, 0.8f, 0.22f, 0.01f, 2);
}

void BasicMeleeRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  const FAim Aim(B.Dir);
  const bool bTablet = B.Combo % 2 == 1;
  const double Side = bTablet ? -1 : 1;
  const FVector2D Impact = FVector2D(B.Origin) + (Aim.U * SwatReach + Aim.Right * (0.16 * Side)) * Cm;
  if (!B.bStepped) Push(Fx, B, B.Source, -Aim.U, 0.05f, 0.07f, 0.26f, 0.2f);
  Fx.Kick(B.Source, Aim.U, 4, 100);
  if (bTablet) {
    auto Tablet = Piece(B, Pixels, PixelGrid, AtHeight(Impact, 0.95), 0.24f, Aim.Yaw, QuarterTurn - 0.5, FlatScale(0.5), 1.8f, FVector4f(6, 0, 0, 0));
    Tablet.Scale1 = FlatScale(0.62);
    Tablet.P1 = B.Combo;
    Fx.Emit(Tablet);
  } else {
    Rail(Fx, B, AtHeight(Impact, 2.5), RailSolid, 0.18f, Aim.Yaw, QuarterTurn, 0.34, 2.4, 1.9f, 0.4f, 24, 5);
  }
  GrowingRing(Fx, B, AtHeight(Impact, 0.07), 0.3f, Aim.Yaw, 0, 0.3, 1.2, 1.7f, FVector4f(3, 8, 0, 1));
  auto Floor = Piece(B, Pixels, PixelGrid, AtHeight(Impact, 0.06), 0.3f, Aim.Yaw, 0, FlatScale(0.95), 1.3f, FVector4f(7, 0, 0, 0));
  Floor.P1 = B.Combo + 3;
  Fx.Emit(Floor);
  KeyChips(Fx, Impact, 0.5f * Cm, Aim.U, 8, 4.5f * Cm, B.Team);
  Fx.LightBurst(B.Now, AtHeight(Impact, 0.7), B.Team, 2.6f * Cm, 1.5f, 0.3f, 0.012f, 3);
}

void BasicHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  const FAim Aim(B.Dir);
  const bool bHeavy = B.bMelee || IsFinisher(B.Combo);
  const float Size = bHeavy ? 1.2f : 1.f;
  const FVector Contact = B.At - Aim.Along(0.34);
  // Dispatch supplies Origin for a located shooter, including one at the map origin.
  if (!B.bMelee && B.Source != cl::view::kNoEntity && (Contact - B.Origin).Size2D() > 1.6 * Cm) {
    const FVector Start = AtHeight(FVector2D(B.Origin), MuzzleHeight) + Aim.Along(0.7);
    const auto Line = LineBetween(Start, Contact);
    Rail(Fx, B, Start, bHeavy ? RailSolid : RailDotted, bHeavy ? 0.26f : 0.2f, Line.Yaw, Line.Pitch, 0.13 * Size, Line.Length / Cm, 1.7f, 0.34f, 34,
         0);
  }
  const auto Brackets =
      Piece(B, Plates, PlateBrackets, B.At, bHeavy ? 0.4f : 0.34f, 0, CameraTilt, FlatScale(0.76 * Size), 1.9f, FVector4f(0.56f, 3.5f, 0.5f, 0));
  Fx.Emit(Brackets);
  auto Key = Piece(B, Keycaps, 0, Contact, 0.24f, Aim.Yaw, -0.5, FVector(0.4 * Size * Cm), 1.5f, FVector4f(0, 0, 0, 0));
  Key.Accent = KeyWhite;
  Key.Scale1 = FVector(Key.Scale0.X, Key.Scale0.Y, 0.14 * Size * Cm);
  Key.Velocity = Aim.Along(0.8);
  Key.Ease = 4.f;
  Fx.Emit(Key);
  Fx.StarFlare(Contact, CoreWhite, (B.bMelee ? 0.8f : 1.0f) * Size * Cm, 0.1f, 2.2f);
  const FVector2D Target(B.At);
  KeyChips(Fx, Target, B.At.Z, Aim.U, bHeavy ? 12 : 7, (bHeavy ? 6.5f : 5.f) * Cm, B.Team);
  if (B.bMelee) {
    GrowingRing(Fx, B, AtHeight(Target, 0.07), 0.3f, Aim.Yaw, 0, 0.5, 1.3, 1.5f, FVector4f(4, 0, 0, 0));
  }
  Fx.LightBurst(B.Now, Contact, B.Team, (bHeavy ? 3.0f : 2.6f) * Cm, bHeavy ? 1.9f : 1.5f, 0.3f, 0.012f, 4);
  Fx.LightBurst(B.Now, AtHeight(Target, 0.4) + Aim.Along(0.5), Brick, 1.7f * Cm, 0.9f, 0.24f, 0.012f, 2);
  Push(Fx, B, B.Target, Aim.U, bHeavy ? 0.24f : 0.12f, bHeavy ? 0.18f : 0.09f, bHeavy ? 0.3f : 0.22f, 0.2f);
  Fx.HitStop(B.Target, B.Now, (bHeavy ? 50.f : 28.f) / MillisecondsPerSecond);
}
}  // namespace

CYBERLANE_REGISTER(Ability, AfkBasicAttack) {
  Registry.Add(TEXT("afk.basicPrep"), {TEXT("afk"), &BasicPrep});
  Registry.Add(TEXT("afk.basicWindup"), {TEXT("afk"), &BasicWindup});
  Registry.Add(TEXT("afk.basicRangedRelease"), {TEXT("afk"), &BasicRangedRelease});
  Registry.Add(TEXT("afk.basicMeleeRelease"), {TEXT("afk"), &BasicMeleeRelease});
  Registry.Add(TEXT("afk.basicHit"), {TEXT("afk"), &BasicHit});
}
