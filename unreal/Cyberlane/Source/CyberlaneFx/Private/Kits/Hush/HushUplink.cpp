// HUSH channel, uplink transitions and respawn. Design: fx/hush.md, "HushUplink.cpp",
// with the start rule in Fx.md section 9. Browser: hushFx/uplinkFx.ts and hushFx/hushKit.ts.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "HushShapes.h"

namespace {
constexpr double Cm = 100.0;
constexpr float Box = 1.7f;
constexpr float BoxBase = 0.02f;
constexpr float HeldLife = 0.09f;
constexpr float LightPicture = 5.f;
constexpr float FramePicture = 1.f;
const FName Plates(TEXT("hush:plates"));
const FName HeadTop(TEXT("socket_head_top"));
const FLinearColor Candle(FColor::FromHex(TEXT("#ffb85c")));

FVector2D Ground(const FCyberlaneFxBeat& Beat) {
  return FVector2D(Beat.At.X, Beat.At.Y) / Cm;
}

void Stamp(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, float Life, float Side = 2.6f, float Height = 0.09f, float Intensity = 1.3f,
           int32 Tag = 0) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = Plates;
  Mesh.At = FVector(Beat.At.X, Beat.At.Y, Height * Cm);
  Mesh.Scale0 = FVector(Side, Side, 1) * Cm;
  Mesh.P1 = 0.f;  // Square stamp, with grille pitch in metres and heat in W.
  Mesh.Extra.X = 0.3f;
  Mesh.Extra.W = Tag ? 0.f : 1.f;
  Mesh.Life = Life;
  Mesh.Mode = Tag ? 1.f : 0.f;
  Mesh.Tag = Tag;
  Mesh.Team = Beat.Team;
  Mesh.Accent = Beat.Accent;
  Mesh.Intensity = Intensity;
  Fx.Emit(Mesh);
}

void Channel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = Ground(Beat);
  const int32 Tag = 3000 + 8 * Beat.Source;
  const float P = Beat.Progress;
  const float Ant = Beat.Anticipation;
  const float Side = Box * (1.f - 0.3f * Ant);
  // Progress adds 2.1 metres to the channel box before the final anticipation lift.
  const float Height = 1.2f + 2.1f * P + 0.6f * Ant;
  for (const bool bFrame : {false, true}) {
    HushShapes::Slab(Fx, HeldLife, At, BoxBase, Side, Height, Side, 0.f, Beat.Team, [&](FCyberlaneFxMesh& Mesh) {
      Mesh.Mode = 1.f;
      Mesh.P1 = bFrame ? FramePicture : LightPicture;
      Mesh.Intensity = bFrame ? 0.9f + 0.4f * Ant : 0.85f + 0.5f * P + 0.5f * Ant;
      Mesh.Extra.X = bFrame ? 0.f : 0.6f + 0.8f * P;
      Mesh.Tag = bFrame ? Tag + 1 : Tag;
    });
  }
  Stamp(Fx, Beat, HeldLife, Side + 0.9f, 0.088f, 0.9f + 0.5f * P, Tag + 2);

  FVector Head;
  const float Focus = Fx.Socket(Beat.Source, HeadTop, Head) ? FMath::Max(1.5, Head.Z / Cm) + 0.45 : 2.62;
  const auto Points = CyberlaneHushLayout::FlameRow(At, FVector2D(1, 0), 0.32);
  const int32 Lit = CyberlaneHushLayout::LitCount(P);
  for (int32 I = 0; I < Points.Num(); ++I) {
    HushShapes::HeldFlame(Fx, Tag + 3 + I, Points[I], Focus, 0.4f + 0.1f * Ant, I < Lit, Beat.Team, true);
  }
  Fx.LightHold(Tag, FVector(Beat.At.X, Beat.At.Y, 1.3 * Cm), Candle, 3.0 * Cm, 0.7f + 0.9f * P + 0.6f * Ant, 0.1f, 3);
  // BeatDispatch applies HushKit's MoteInterval and hands us its pulse.
  if (Beat.bMote) {
    HushShapes::Embers(Fx, At, 0.45f * Side, 2, Beat.Team, 1.1f, 0.15f);
  }
}

void BoxTransition(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, float Life, float StartSide, float StartHeight, float EndSide,
                   float EndHeight, float Ease, float Picture, float Intensity, float FootGlow) {
  HushShapes::Slab(Fx, Life, Ground(Beat), BoxBase, StartSide, StartHeight, StartSide, 0.f, Beat.Team, [&](FCyberlaneFxMesh& Mesh) {
    Mesh.Scale1 = FVector(EndSide, EndSide, EndHeight) * Cm;
    Mesh.Ease = Ease;
    Mesh.P1 = Picture;
    Mesh.Intensity = Intensity;
    Mesh.Extra.X = FootGlow;
    if (Picture == FramePicture) {
      Mesh.Extra.W = HushShapes::FlashShare(Life);
    }
  });
}

void BoxedRow(FCyberlaneFxRuntime& Fx, const FVector2D& At, const FLinearColor& Team, float Spacing, float Height, float Life, float LightOver,
              float OutFrom, float Intensity = 1.25f) {
  const auto Points = CyberlaneHushLayout::FlameRow(At, FVector2D(1, 0), Spacing);
  HushShapes::FFlameRowLook Look;
  Look.Height = Height;
  Look.Base = 2.9f;
  Look.Life = Life;
  Look.LightOver = LightOver;
  Look.OutFrom = OutFrom;
  Look.bBoxed = true;
  Look.Intensity = Intensity;
  HushShapes::Flames(Fx, MakeArrayView(Points.GetData(), Points.Num()), Team, Look);
}

enum class EBoxTransition { Depart, Arrive };

void FinishTransition(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, const FVector2D& At, EBoxTransition Transition) {
  const bool bDepart = Transition == EBoxTransition::Depart;
  Fx.Schedule(Beat.Now + (bDepart ? 0.1 : 0.15), [At, Team = Beat.Team, bDepart](FCyberlaneFxRuntime& Runtime) {
    HushShapes::Embers(Runtime, At, bDepart ? 0.9f : 1.0f, bDepart ? 12 : 8, Team, bDepart ? 1.5f : 1.3f, bDepart ? 0.4f : 0.3f);
  });
  HushShapes::CandleLight(Fx, At, 1.6f, 4.0f, bDepart ? 2.4f : 2.2f, bDepart ? 0.5f : 0.6f, bDepart ? 0.012f : 0.02f, 5);
}

void Depart(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = Ground(Beat);
  BoxTransition(Fx, Beat, 0.34f, 1.19f, 3.9f, 0.12f, 9.f, 3.4f, LightPicture, 1.9f, 1.6f);
  BoxTransition(Fx, Beat, 0.3f, 1.19f, 3.9f, 0.2f, 7.f, 3.4f, FramePicture, 1.1f, 0.f);
  Stamp(Fx, Beat, 1.1f);
  BoxedRow(Fx, At, Beat.Team, 0.32f, 0.5f, 0.5f, 0.f, 0.3f, 1.5f);
  FinishTransition(Fx, Beat, At, EBoxTransition::Depart);
}

void Arrive(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = Ground(Beat);
  BoxTransition(Fx, Beat, 0.95f, 0.14f, 8.f, Box, 3.2f, 4.f, LightPicture, 1.7f, 1.5f);
  BoxTransition(Fx, Beat, 0.95f, 0.3f, 6.f, Box, 3.2f, 4.f, FramePicture, 1.1f, 0.f);
  Stamp(Fx, Beat, 1.2f);
  Fx.Schedule(Beat.Now + 0.12, [At, Team = Beat.Team](FCyberlaneFxRuntime& Runtime) { BoxedRow(Runtime, At, Team, 0.36f, 0.5f, 1.5f, 0.25f, 0.8f); });
  Fx.Schedule(Beat.Now + 0.1, [At](FCyberlaneFxRuntime& Runtime) { HushShapes::Dust(Runtime, At, 1.3f, 10); });
  FinishTransition(Fx, Beat, At, EBoxTransition::Arrive);
}

void BreakChannel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = Ground(Beat);
  HushShapes::Slab(Fx, 0.36f, At, BoxBase, Box, 2.2f, Box, 0.f, Beat.Team, [](FCyberlaneFxMesh& Mesh) {
    Mesh.P1 = FramePicture;
    Mesh.Extra.W = 0.1167f;  // Birth flash at strength 0.6, as a share of the break lifetime.
  });
  BoxedRow(Fx, At, Beat.Team, 0.32f, 0.4f, 0.4f, 0.f, 0.05f);
  HushShapes::Chips(Fx, At, 1.4f, FVector2D::ZeroVector, 10, Beat.Team, 3.2f, 2.f);
  HushShapes::CandleLight(Fx, At, 1.3f, 2.8f, 1.0f, 0.3f, 0.012f, 2);
}

}  // namespace

CYBERLANE_REGISTER(Ability, HushUplink) {
  Registry.Add(TEXT("hush.uplinkChannel"), {TEXT("hush"), &Channel});
  Registry.Add(TEXT("hush.uplinkDepart"), {TEXT("hush"), &Depart});
  Registry.Add(TEXT("hush.uplinkArrive"), {TEXT("hush"), &Arrive});
  Registry.Add(TEXT("hush.respawn"), {TEXT("hush"), &Arrive});
  Registry.Add(TEXT("hush.uplinkBreak"), {TEXT("hush"), &BreakChannel});
  // Fx.md section 9: the first channel frame supplies the entire start picture.
  Registry.Add(TEXT("hush.uplinkStart"), {TEXT("hush"), [](FCyberlaneFxRuntime&, const FCyberlaneFxBeat&) {}});
}
