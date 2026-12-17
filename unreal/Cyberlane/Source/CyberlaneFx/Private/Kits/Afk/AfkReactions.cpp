// AFK's hit reactions, emotes and Uplink, from fx/afk.md § AfkReactions.cpp and Fx.md §9.
// Browser counterpart: packages/client/src/game/afkFx/reactions.ts, lines 1–128.
#include "AfkPalette.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneFxSparks.h"

namespace {
using namespace CyberlaneAfk;

constexpr double Cm = 100.0;
constexpr float SecondsPerMs = 0.001f;
constexpr float EmoteEast = 1.0f;
constexpr float EmoteHeight = 2.15f;
const FLinearColor BreakRed = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#ff3b4a")));
const FLinearColor CoreWhite = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#fff3e2")));
const FName Plates(TEXT("afk:plates")), Pixels(TEXT("afk:pixels")), Rails(TEXT("afk:rails")), Keycaps(TEXT("afk:keycaps"));

FVector AtHeight(const FVector& At, double Height) {
  return FVector(At.X, At.Y, Height * Cm);
}

FVector FlatScale(double Half) {
  return FVector(Half, Half, 1) * Cm;
}

// MeshPools composes sheet angles as R_z(Yaw) * R_x(-Pitch) * R_y(-Roll) via CyberlaneFxRot.
FRotator SheetRotation(double Yaw, double Pitch) {
  return CyberlaneFxRot(Yaw, Pitch);
}

FCyberlaneFxMesh Piece(FName Pool, float Mode, const FVector& At, const FVector& Scale, const FLinearColor& Team, float Life, float Intensity,
                       FVector4f Extra = FVector4f(0, 0, 0, 0)) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = Pool;
  Mesh.Mode = Mode;
  Mesh.At = At;
  Mesh.Scale0 = Scale;
  Mesh.Team = Team;
  Mesh.Accent = Pool == Keycaps ? KeyWhite : Brick;
  Mesh.Life = Life;
  Mesh.Intensity = Intensity;
  Mesh.Extra = Extra;
  return Mesh;
}

void Emote(FCyberlaneFxRuntime& Fx, const FVector& At, float Height, float Glyph, float Half, float Life, const FLinearColor& Colour) {
  const FVector Beside = AtHeight(At, Height) + FVector(EmoteEast * Cm, 0, 0);
  auto Mesh = Piece(Pixels, PixelEmote, Beside, FlatScale(0.4 * Half), Colour, Life, 1.9f);
  Mesh.Accent = KeyWhite;
  Mesh.Scale1 = FlatScale(Half);
  Mesh.Velocity.Z = 0.25 * Cm;
  Mesh.Rot = SheetRotation(0, CameraTilt);
  Mesh.Extra.X = Glyph;
  Mesh.Ease = 6;
  Fx.Emit(Mesh);
}

void HitPush(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, const FVector& Direction, float Slide, float Tilt) {
  FCyberlaneBodyPush Push;
  Push.Dir = FVector2D(Direction);
  Push.Slide = Slide * Cm;
  Push.Tilt = Tilt;
  Push.Life = 0.26f;
  Push.Attack = 0.2f;
  Fx.Push(Beat.Target, Beat.Now, Push);
}

void ProgramHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  const bool Heavy = B.bUltimate || B.Shape == TEXT("line") || B.Shape == TEXT("circle");
  const float Size = Heavy ? 1.2f : 1.f;
  const FVector U = B.Dir.GetSafeNormal2D();
  auto Brackets = Piece(Plates, PlateBrackets, B.At, FlatScale(0.8 * Size), B.Team, 0.36f, 1.9f, FVector4f(0.56f, 3.5f, 0.5f, 0));
  Brackets.Rot = SheetRotation(0, CameraTilt);
  Fx.Emit(Brackets);

  const FVector Contact = B.At - U * (0.34 * Cm);
  auto Cap = Piece(Keycaps, 0, Contact, FVector(0.44 * Size * Cm), B.Team, 0.26f, 1.5f);
  Cap.Scale1 = FVector(Cap.Scale0.X, Cap.Scale0.Y, 0.15 * Size * Cm);
  Cap.Velocity = U * (0.8 * Cm);
  Cap.Rot = SheetRotation(FMath::Atan2(U.X, U.Y), -0.5);
  Cap.Ease = 4;
  Fx.Emit(Cap);
  Fx.StarFlare(Contact, CoreWhite, 0.9 * Size * Cm, 0.1f, 2.2f);
  KeyChips(Fx, FVector2D(B.At), B.At.Z, FVector2D(U), Heavy ? 12 : 8, (Heavy ? 6.5 : 5) * Cm, B.Team);
  Fx.LightBurst(B.Now, B.At, B.Team, 2.8 * Cm, Heavy ? 1.9f : 1.4f, 0.3f, 0.012f, 3);
  HitPush(Fx, B, U, Heavy ? 0.22f : 0.12f, Heavy ? 0.16f : 0.08f);
  Fx.HitStop(B.Target, B.Now, (Heavy ? 50 : 30) * SecondsPerMs);
}

void TakeHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  const FVector U = B.Dir.GetSafeNormal2D();
  HitPush(Fx, B, U, B.bHeavy ? 0.18f : 0.1f, 0);
  const FVector PanelAt = B.At - U * (0.7 * Cm) + FVector(0, 0, 0.1 * Cm);
  auto Panel = Piece(Pixels, PixelGrid, PanelAt, FlatScale(B.bHeavy ? 0.52 : 0.42), B.Team, 0.26f, 1.6f);
  Panel.Accent = CoreWhite;
  Panel.Rot = SheetRotation(FMath::Atan2(-U.X, -U.Y), UE_PI / 2 - 0.35);
  Panel.P1 = B.Now;
  Panel.Extra.X = 5;
  Fx.Emit(Panel);
  KeyChips(Fx, FVector2D(B.At - U * (0.5 * Cm)), B.At.Z, FVector2D(U), B.bHeavy ? 7 : 4, 4 * Cm, B.Team);
  if (B.bHeavy) Emote(Fx, B.At, EmoteHeight, GlyphAlert, 0.3f, 0.5f, B.Team);
  Fx.LightBurst(B.Now, B.At - U * (0.6 * Cm), B.Team, 2.0 * Cm, 1.1f, 0.22f, 0.012f, 2);
}

FCyberlaneFxMesh SquareRing(const FVector& At, const FLinearColor& Team, float Life, float Start, float End, float Intensity, FVector4f Extra) {
  auto Ring = Piece(Plates, PlateSquareRing, AtHeight(At, 0.07), FlatScale(Start), Team, Life, Intensity, Extra);
  Ring.Scale1 = FlatScale(End);
  return Ring;
}

void ScatterChips(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B, float Height, float Offset, int32 Count, float Speed) {
  for (int32 I = 0; I < 4; ++I) {
    const double Angle = I * UE_PI / 2 + Offset;
    KeyChips(Fx, FVector2D(B.At), Height * Cm, FVector2D(FMath::Sin(Angle), FMath::Cos(Angle)), Count, Speed * Cm, B.Team);
  }
}

void GroundLight(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B, float Height, const FLinearColor& Colour, float Radius, float Peak, float Life,
                 float Attack, int32 Priority) {
  Fx.LightBurst(B.Now, AtHeight(B.At, Height), Colour, Radius * Cm, Peak, Life, Attack, Priority);
}

void PixelFloor(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B, float Height, float Half, float Life, float Intensity, const FLinearColor& Accent,
                float Pattern, FVector4f Extra) {
  auto Floor = Piece(Pixels, PixelGrid, AtHeight(B.At, Height), FlatScale(Half), B.Team, Life, Intensity, Extra);
  Floor.Accent = Accent;
  Floor.P1 = Pattern;
  Fx.Emit(Floor);
}

void Kill(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  Emote(Fx, B.At, 1.9f, GlyphDead, 0.4f, 1.0f, B.Team);
  auto Ring = SquareRing(B.At, B.Team, 0.6f, 0.5f, 2.0f, 1.7f, FVector4f(4, 10, 1, 1));
  Ring.Rot = SheetRotation(UE_PI / 4, 0);
  Ring.Ease = 3;
  Fx.Emit(Ring);
  ScatterChips(Fx, B, 0.6f, 0.4f, 4, 4.5f);
  GroundLight(Fx, B, 1.0, B.Team, 3.0, 1.6f, 0.5f, 0.02f, 3);
}

void Death(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  Emote(Fx, B.At, 1.7f, GlyphDead, 0.4f, 1.3f, B.Team);
  PixelFloor(Fx, B, 0.05, 1.6, 1.1f, 1.0f, BreakRed, 8, FVector4f(10, 2, 1, 0));
  Fx.Emit(SquareRing(B.At, BreakRed, 0.7f, 1.5f, 0.7f, 1.2f, FVector4f(2, 12, -1.5f, 0)));
  ScatterChips(Fx, B, 1.3f, 0, 5, 3);
  GroundLight(Fx, B, 0.9, BreakRed, 2.6, 1.2f, 0.6f, 0.02f, 2);
}

FCyberlaneFxMesh VerticalRail(const FVector& At, const FLinearColor& Team, float Mode, float Life, float Width, float Pitch, float Intensity,
                              FVector4f Extra) {
  // E0 is the length in metres, also used to stretch the rail along local +Y.
  auto Rail = Piece(Rails, Mode, At, FVector(Width, Extra.X, Width) * Cm, Team, Life, Intensity, Extra);
  Rail.Rot = SheetRotation(0, Pitch);
  return Rail;
}

void Arrive(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  Fx.Emit(VerticalRail(AtHeight(B.At, 9), B.Team, RailSolid, 0.4f, 0.7f, UE_PI / 2, 1.9f, FVector4f(9, 0.8f, 40, 5)));
  Fx.Emit(Piece(Plates, PlateBrackets, AtHeight(B.At, 0.07), FlatScale(1.8), B.Team, 0.7f, 1.7f, FVector4f(0.55f, 3.5f, 0.45f, 0)));
  PixelFloor(Fx, B, 0.06, 1.5, 0.5f, 1.3f, Brick, 9, FVector4f(10, 0, 1, 0));
  Emote(Fx, B.At, EmoteHeight, GlyphSmile, 0.3f, 0.8f, B.Team);
  GroundLight(Fx, B, 1.2, B.Team, 3.4, 2.0f, 0.5f, 0.012f, 4);
}

void Depart(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  Fx.Emit(VerticalRail(AtHeight(B.At, 0.1), B.Team, RailSolid, 0.42f, 0.8f, -UE_PI / 2, 2.0f, FVector4f(10, 0.8f, 46, 6)));
  auto Ring = SquareRing(B.At, B.Team, 0.5f, 1.3f, 2.2f, 1.8f, FVector4f(4, 0, 0, 1));
  Ring.Ease = 3;
  Fx.Emit(Ring);
  const FVector Centre = AtHeight(B.At, 0.3);
  auto Cap = Piece(Keycaps, 0, Centre, FVector(0.34 * Cm), B.Team, 0.5f, 1.5f);
  Cap.Velocity.Z = 6 * Cm;
  Cap.Spin = SheetRotation(2 * UE_PI, 0);
  for (double South : {0.9, -0.9}) {
    for (double East : {0.9, -0.9}) {
      Cap.At = Centre + FVector(East, South, 0) * Cm;
      Fx.Emit(Cap);
    }
  }
  Fx.StarFlare(AtHeight(B.At, 1.6), CoreWhite, 1.4 * Cm, 0.14f, 2.4f);
  GroundLight(Fx, B, 1.4, B.Team, 3.6, 2.3f, 0.45f, 0.012f, 4);
}

void BreakOff(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  Fx.Emit(SquareRing(B.At, BreakRed, 0.4f, 1.3f, 1.7f, 1.6f, FVector4f(4, 12, 3, 0)));
  Emote(Fx, B.At, EmoteHeight, GlyphAlert, 0.3f, 0.5f, BreakRed);
  KeyChips(Fx, FVector2D(B.At), 1.6 * Cm, FVector2D(0, 1), 6, 3 * Cm, B.Team);
}

void UplinkChannel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  const float P = B.Progress;
  const float Lit = 1.1f + 0.6f * P + 0.5f * B.Anticipation;
  auto Frame = Piece(Plates, PlateProgress, AtHeight(B.At, 0.07), FlatScale(1.3), B.Team, 0.1f, Lit, FVector4f(P, 3, 0, 0));
  Frame.Tag = UplinkTagBase + B.Source;
  Fx.Emit(Frame);

  const float Reach = 1.2f + 2.2f * P + 3 * B.Anticipation;
  int32 Tag = UplinkAntennaTagBase + 2 * B.Source;
  static const FName Sockets[] = {TEXT("socket_muzzle"), TEXT("socket_screen")};
  for (const FName Socket : Sockets) {
    FVector At;
    if (!Fx.Socket(B.Source, Socket, At)) continue;
    auto Rail = VerticalRail(At, B.Team, RailDotted, 0.1f, 0.1f, -UE_PI / 2, Lit, FVector4f(Reach, 0.3f, 4 + 10 * P, 0));
    Rail.Tag = Tag++;
    Fx.Emit(Rail);
  }
  Fx.LightHold(Frame.Tag, AtHeight(B.At, 1.4), B.Team, 2.8 * Cm, 0.5f + 0.8f * P, 0.1f, 2);
  if (!B.bMote) return;

  constexpr double Edge = 1.25;
  const int32 Side = FMath::RandRange(0, 3);
  const double Along = FMath::FRandRange(-Edge, Edge);
  const FVector2D Offset = Side < 2 ? FVector2D(Along, Side == 0 ? Edge : -Edge) : FVector2D(Side == 2 ? Edge : -Edge, Along);
  FCyberlaneSparkSpec Mote;
  Mote.Kind = ECyberlaneSpark::Diamond;
  Mote.Origin = AtHeight(B.At, 0.1) + FVector(Offset, 0) * Cm;
  Mote.Velocity.Z = (1.6 + 2.2 * P) * Cm;
  const float ColourDraw = FMath::FRand();
  Mote.Colour = ColourDraw < 0.3f ? KeyWhite : B.Team;
  Mote.Size = 0.08 * Cm;
  Mote.Life = 0.7f;
  Mote.Hdr = 1.6f;
  Mote.Gravity = -0.5 * Cm;
  Mote.Drag = 0.4f;
  Mote.Spin = 5;
  Fx.Sparks().Emit(Mote);
}
}  // namespace

CYBERLANE_REGISTER(Ability, AfkReactions) {
  const FName Kit(TEXT("afk"));
  Registry.Add(TEXT("afk.programHit"), {Kit, &ProgramHit});
  Registry.Add(TEXT("afk.takeHit"), {Kit, &TakeHit});
  Registry.Add(TEXT("afk.kill"), {Kit, &Kill});
  Registry.Add(TEXT("afk.death"), {Kit, &Death});
  Registry.Add(TEXT("afk.respawn"), {Kit, &Arrive});
  Registry.Add(TEXT("afk.uplinkChannel"), {Kit, &UplinkChannel});
  // Fx.md §9: start has no independent recipe. Consume the beat without the browser's abort flash.
  Registry.Add(TEXT("afk.uplinkStart"), {Kit, [](FCyberlaneFxRuntime&, const FCyberlaneFxBeat&) {}});
  Registry.Add(TEXT("afk.uplinkBreak"), {Kit, &BreakOff});
  Registry.Add(TEXT("afk.uplinkDepart"), {Kit, &Depart});
  Registry.Add(TEXT("afk.uplinkArrive"), {Kit, &Arrive});
}
