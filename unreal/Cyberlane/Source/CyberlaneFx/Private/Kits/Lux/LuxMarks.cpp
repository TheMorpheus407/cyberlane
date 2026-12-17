// LUX's reusable marks, aim and socket helpers, from "LuxMarks.cpp" in docs/unreal/modules/fx/lux.md
// and the LUX kit in Fx.md. Browser counterparts: luxFx/marks.ts:1-110 and luxFx/draw.ts:38-64 (aimOf at 57-64).
#include "LuxMarks.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFxRuntime.h"

namespace {
const double CentimetresPerMetre = CyberlaneCoords::MapToWorld(1.0, 0.0).X;
constexpr float ShutterLead = 0.07f;
const FLinearColor Pearl(FColor::FromHex(TEXT("fff4e4")));
const FLinearColor Champagne(FColor::FromHex(TEXT("f2d39b")));
const FLinearColor Gold(FColor::FromHex(TEXT("d9a441")));
const FName Pip(TEXT("pip"));
const FName GlyphPool(TEXT("lux:glyphs"));

// "Sockets" lists the bone search order and the height for an undrawn figure.
struct FSocketSpec {
  FName Name;
  float Height;
  FName Bones[3];
};

const FSocketSpec& SocketSpec(FName Name) {
  static const FSocketSpec Sockets[] = {{TEXT("applicator"), 1.3f, {TEXT("socket_applicator_tip"), TEXT("socket_hand_r")}},
                                        {Pip, 1.55f, {TEXT("socket_pip_lens"), TEXT("socket_shoulder_l")}},
                                        {TEXT("ponytail"), 1.2f, {TEXT("spring_pony_end"), TEXT("spring_hair_end"), TEXT("socket_head_top")}},
                                        {TEXT("headTop"), 1.82f, {TEXT("socket_head_top"), TEXT("head")}}};
  for (const FSocketSpec& Spec : Sockets) {
    if (Spec.Name == Name) return Spec;
  }
  static const FSocketSpec Unknown{};
  return Unknown;
}

struct FResolvedSocket {
  const FSocketSpec& Spec;
  FName Bone = NAME_None;
  FVector Point = FVector::ZeroVector;

  FName AnchorBone() const { return Bone.IsNone() ? Spec.Bones[0] : Bone; }

  FVector WorldPoint(const FVector& Ground) const { return Bone.IsNone() ? Ground + CyberlaneCoords::MapToWorld(0, 0, Spec.Height) : Point; }
};

FResolvedSocket ResolveSocket(const FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, FName Socket) {
  FResolvedSocket Result{SocketSpec(Socket)};
  for (FName Bone : Result.Spec.Bones) {
    if (!Bone.IsNone() && Fx.Socket(Unit, Bone, Result.Point)) {
      Result.Bone = Bone;
      break;
    }
  }
  return Result;
}

FCyberlaneFxMesh Glyph(const FLinearColor& Colour, float From, float To, float Life) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = GlyphPool;
  Mesh.Team = Colour;
  Mesh.Accent = Champagne;
  Mesh.Scale0 = FVector(From * CentimetresPerMetre);
  Mesh.Scale1 = FVector(To * CentimetresPerMetre);
  Mesh.Life = Life;
  Mesh.bBillboard = true;
  return Mesh;
}

constexpr float IrisCloses = -1.f;
constexpr float IrisOpens = -2.f;

FCyberlaneFxMesh Shutter(const FLinearColor& Colour, float From, float To, float Life, float IrisProgram, float LineWeight, float Intensity) {
  FCyberlaneFxMesh Mesh = Glyph(Colour, From, To, Life);
  Mesh.Mode = 1.f;
  Mesh.Intensity = Intensity;
  Mesh.Extra = FVector4f(IrisProgram, LineWeight, 0, 0);
  return Mesh;
}
}  // namespace

void CyberlaneLuxSparkle(FCyberlaneFxRuntime& Fx, const FVector& At, float Size, float Life) {
  Fx.StarFlare(At, Pearl, Size * CentimetresPerMetre, Life, 2.3f);
  Fx.StarFlare(At, Champagne, Size * 0.5f * CentimetresPerMetre, Life * 0.8f, 1.8f);
}

void CyberlaneLuxRingPop(FCyberlaneFxRuntime& Fx, const FVector& At, const FLinearColor& Colour, float From, float To, float Life) {
  FCyberlaneFxMesh Mesh = Glyph(Colour, From, To, Life);
  Mesh.At = At;
  Mesh.Mode = 0.f;
  Mesh.Intensity = 1.5f;
  Mesh.Extra.Y = 1.3f;
  Mesh.Ease = 3.2f;
  Fx.Emit(Mesh);
}

void CyberlaneLuxPipShutter(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, const FVector& Ground, const FLinearColor& Colour, float CloseIn) {
  // The closing iris reaches blackout at this fraction of its life.
  const float Life = FMath::Max(0.06f, CloseIn / 0.55f);
  FCyberlaneFxMesh Mesh = Shutter(Colour, 0.26f, 0.26f, Life, IrisCloses, 1.6f, 1.6f);
  CyberlaneLuxOnSocket(Fx, Mesh, Unit, Pip, Ground);
  Fx.Emit(Mesh);
}

void CyberlaneLuxPipShutterAhead(FCyberlaneFxRuntime& Fx, double Now, cl::view::EntityId Unit, const FVector& Ground, const FLinearColor& Colour,
                                 float ReleaseIn) {
  const float Lead = FMath::Min(ReleaseIn, ShutterLead);
  Fx.Schedule(Now + ReleaseIn - Lead,
              [Unit, Ground, Colour, Lead](FCyberlaneFxRuntime& Runtime) { CyberlaneLuxPipShutter(Runtime, Unit, Ground, Colour, Lead); });
}

void CyberlaneLuxPipFlash(FCyberlaneFxRuntime& Fx, double Now, cl::view::EntityId Unit, const FVector& Ground, const FLinearColor& Colour,
                          bool bStrong) {
  constexpr float StrongOpenHalfSize = 0.345f;
  constexpr float WeakOpenHalfSize = 0.276f;
  FCyberlaneFxMesh Mesh = Shutter(Colour, bStrong ? 0.3f : 0.24f, bStrong ? StrongOpenHalfSize : WeakOpenHalfSize, 0.18f, IrisOpens, 1.6f, 1.6f);
  CyberlaneLuxOnSocket(Fx, Mesh, Unit, Pip, Ground);
  const FVector Point = Mesh.AnchorStart.Get(Mesh.At);  // without a unit the piece stands at the point itself
  Fx.StarFlare(Point, Pearl, (bStrong ? 0.7f : 0.45f) * CentimetresPerMetre, 0.1f, 2.4f);
  Fx.LightBurst(Now, Point, Pearl, (bStrong ? 2.0f : 1.5f) * CentimetresPerMetre, bStrong ? 0.9f : 0.55f, 0.14f, 0.01f, 3);
  Fx.Emit(Mesh);
}

void CyberlaneLuxShutterClick(FCyberlaneFxRuntime& Fx, double Now, float Delay, const FVector& At, const FLinearColor& Colour, float Size) {
  FCyberlaneFxMesh Mesh = Shutter(Colour, Size, 0.9f * Size, 0.22f, IrisCloses, 1.2f, 1.5f);
  Mesh.At = At;
  Mesh.Delay = Delay;
  Fx.Emit(Mesh);
  Fx.Schedule(Now + Delay + ShutterLead, [At, Size](FCyberlaneFxRuntime& Runtime) { CyberlaneLuxSparkle(Runtime, At, 1.5f * Size); });
}

void CyberlaneLuxGlitter(FCyberlaneFxRuntime& Fx, const FVector& At, const FVector& Dir, int32 Count, float Speed, float Spread) {
  // Callers supply the lift in Dir.Z, including the recipe direction "(u, up 0.25)".
  // Draw in sheet order (ground X, up, ground Y), then assemble in Unreal axes.
  constexpr float StreakStretch = 3.8f;  // Standard streak aspect ratio from Fx.md section 5.5.
  const FLinearColor Colours[] = {Pearl, Gold, Champagne, Champagne};
  constexpr int32 InlineGlitterCount = 32;
  TArray<FCyberlaneSparkSpec, TInlineAllocator<InlineGlitterCount>> Glitter;
  const int32 Num = Fx.ScaledCount(Count);
  FRandomStream& Random = Fx.Random();  // every "rnd" of the sheet is drawn from the runtime's stream
  for (int32 I = 0; I < Num; ++I) {
    const float SideX = Random.FRandRange(-Spread, Spread);
    const float Lift = Random.FRandRange(-0.42f, 0.98f);
    const float SideY = Random.FRandRange(-Spread, Spread);
    const FVector Direction = (Dir + FVector(SideX, SideY, Lift * Spread)).GetSafeNormal();
    const float SpeedFactor = Random.FRandRange(0.45f, 1.25f);
    const bool bFlake = I % 3 != 0;
    const float OffsetX = Random.FRandRange(-0.08f, 0.08f);
    const float OffsetUp = Random.FRandRange(-0.07f, 0.07f);
    const float OffsetY = Random.FRandRange(-0.08f, 0.08f);

    FCyberlaneSparkSpec& Spark = Glitter.AddDefaulted_GetRef();
    Spark.Kind = bFlake ? ECyberlaneSpark::Diamond : ECyberlaneSpark::Streak;
    Spark.Origin = At + FVector(OffsetX, OffsetY, OffsetUp) * CentimetresPerMetre;
    Spark.Velocity = Direction * (Speed * SpeedFactor * CentimetresPerMetre);
    Spark.Colour = Colours[I % 4];
    const float Size = Random.FRandRange(bFlake ? 0.045f : 0.05f, 0.09f);
    Spark.Size = Size * CentimetresPerMetre;
    Spark.Life = Random.FRandRange(bFlake ? 0.34f : 0.2f, bFlake ? 0.60f : 0.34f);
    Spark.Gravity = (bFlake ? 3.2f : 6.f) * CentimetresPerMetre;
    Spark.Drag = bFlake ? 3.2f : 2.4f;
    Spark.Stretch = bFlake ? 1.f : StreakStretch;
    Spark.Hdr = 1.7f;
  }
  ACyberlaneFxSparks& Pool = Fx.Sparks();
  Pool.Emit(Glitter);
}

FCyberlaneLuxAim CyberlaneLuxAimOf(const FVector& Dir) {
  FCyberlaneLuxAim Aim;
  const FVector2D Ground(Dir.X, Dir.Y);
  const double Length = Ground.Size();
  Aim.U = Length > 0.0 ? Ground / Length : FVector2D::ZeroVector;
  Aim.N = FVector2D(Aim.U.Y, -Aim.U.X);
  Aim.Yaw = FMath::Atan2(Aim.U.X, Aim.U.Y);
  return Aim;
}

// "the s point" reads the socket once.
bool CyberlaneLuxSocketPoint(const FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, FName Socket, const FVector& Ground, FVector& Out, FName* Bone) {
  const FResolvedSocket Resolved = ResolveSocket(Fx, Unit, Socket);
  Out = Resolved.WorldPoint(Ground);
  if (Bone) *Bone = Resolved.Bone;
  return !Resolved.Bone.IsNone();
}

// "on socket s" keeps the starting point until the runtime can sample the bone.
void CyberlaneLuxOnSocket(const FCyberlaneFxRuntime& Fx, FCyberlaneFxMesh& Mesh, cl::view::EntityId Unit, FName Socket, const FVector& Ground,
                          const FVector& Offset) {
  const FResolvedSocket Resolved = ResolveSocket(Fx, Unit, Socket);
  if (Unit == cl::view::kNoEntity) {
    // No unit to ride (a beat played without a body): the piece stands where the socket is taken to be.
    Mesh.At = Resolved.WorldPoint(Ground) + Offset;
    return;
  }
  Mesh.AnchorUnit = Unit;
  Mesh.AnchorSocket = Resolved.AnchorBone();
  Mesh.AnchorStart = Resolved.WorldPoint(Ground);
  Mesh.At = Offset;
}

// A recipe's "socket trail on s" hands its socket trail parameters directly to the runtime.
int32 CyberlaneLuxStartTrail(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, FName Socket, FCyberlaneFxTrail Trail) {
  if (Trail.Pool.IsNone()) Trail.Pool = TEXT("lux:ribbons");
  return Fx.TrailStart(Unit, ResolveSocket(Fx, Unit, Socket).AnchorBone(), Trail);
}
