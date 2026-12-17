// Strips through given points, drawn for one frame: the ribbon of a socket trail (Runtime/SocketTrails.cpp), of a
// hand's sweep, of an arc between bodies. Each strip is one procedural mesh component of the runtime's spark actor,
// taken from a set that grows with the most strips ever asked for in one frame and is reused frame after frame; the
// engine owns the renderer objects. The strip's geometry is the socket trail's of fx/shared.md, "SocketTrails.cpp"
// ("The strip"; luxFx/trailPath.ts:96-145): two vertices per point, across the path as the camera sees it.
#include "Runtime/Strips.h"
#include "CyberlaneFxRuntime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Runtime/DrawOrder.h"
#include "Runtime/FxLog.h"
#include "Runtime/MeshPools.h"

namespace CyberlaneFxStrips {
// More than any fight asks for at once (32 hand trails, 14 socket trails, 20 arcs of 4 hops are the callers' own
// bounds); a strip asked for beyond it is not drawn and logged once.
constexpr int32 MostStrips = 160;

/** One strip's component, kept from frame to frame. */
struct FDrawnStrip {
  TWeakObjectPtr<UProceduralMeshComponent> Mesh;
  TWeakObjectPtr<UMaterialInstanceDynamic> Surface;
  TWeakObjectPtr<UMaterialInterface> SurfaceOf;  // the pool's material Surface was made from
  int32 Priority = MIN_int32;
  bool bShown = false;
};

/** The strips of a runtime and the arrays one is written from (kept, so that a frame allocates nothing new). */
struct FStrips {
  TArray<FDrawnStrip> Drawn;
  int32 Asked = 0;  // strips asked for since the frame began: the first `Asked` components are in use
  bool bSaidFull = false;
  TArray<FVector> Vertices, Normals;
  TArray<FVector2D> UVs;
  TArray<int32> Triangles;
  const TArray<FLinearColor> NoColours;
  const TArray<FProcMeshTangent> NoTangents;
};

// Every strip has the full number of vertices and triangles from the start; a shorter path leaves the rest of them
// folded onto its last point.
UProceduralMeshComponent* MakeMesh(FStrips& Strips, ACyberlaneFxSparks& Owner) {
  UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(&Owner, NAME_None, RF_Transient);
  Owner.AddInstanceComponent(Mesh);
  Mesh->SetMobility(EComponentMobility::Movable);
  Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Mesh->SetGenerateOverlapEvents(false);
  Mesh->SetCanEverAffectNavigation(false);
  Mesh->SetCastShadow(false);
  Mesh->bUseAsyncCooking = false;
  Mesh->SetVisibility(false);
  Mesh->RegisterComponent();
  if (Strips.Triangles.IsEmpty()) {
    for (int32 Point = 0; Point + 1 < MostPoints; ++Point) {
      const int32 A = Point * 2;
      Strips.Triangles.Append({A, A + 1, A + 2, A + 1, A + 3, A + 2});
    }
  }
  Strips.Vertices.Init(FVector::ZeroVector, MostPoints * 2);
  Strips.Normals.Init(FVector::UpVector, MostPoints * 2);
  Strips.UVs.Init(FVector2D::ZeroVector, MostPoints * 2);
  Mesh->CreateMeshSection_LinearColor(0, Strips.Vertices, Strips.Triangles, Strips.Normals, Strips.UVs, Strips.NoColours, Strips.NoTangents, false);
  return Mesh;
}

// Two vertices per point at -/+ across x the half width; UV.x runs from 0 at the first point to 1 at the last.
void Write(FStrips& Strips, TConstArrayView<FVector> Path, float HalfWidth, const FVector& ViewForward) {
  const int32 Count = Path.Num();
  Strips.Vertices.SetNumUninitialized(MostPoints * 2, EAllowShrinking::No);
  Strips.Normals.SetNumUninitialized(MostPoints * 2, EAllowShrinking::No);
  Strips.UVs.SetNumUninitialized(MostPoints * 2, EAllowShrinking::No);
  FVector Across = FVector::ZeroVector;
  for (int32 Index = 0; Index < MostPoints; ++Index) {
    const int32 Point = FMath::Min(Index, Count - 1);
    if (Index < Count) {
      // The tangent from the neighbours (the ends use themselves). Without a length the previous point's across
      // is used; one that turns against the previous is flipped.
      const FVector Tangent = Path[FMath::Min(Point + 1, Count - 1)] - Path[FMath::Max(Point - 1, 0)];
      FVector Here = FVector::CrossProduct(Tangent, ViewForward);
      if (Here.Normalize()) {
        if (FVector::DotProduct(Here, Across) < 0.0) Here = -Here;
        Across = Here;
      }
    }
    const FVector Half = Index < Count ? Across * HalfWidth : FVector::ZeroVector;
    const double Along = static_cast<double>(Point) / (Count - 1);
    Strips.Vertices[Index * 2] = Path[Point] - Half;
    Strips.Vertices[Index * 2 + 1] = Path[Point] + Half;
    Strips.Normals[Index * 2] = Strips.Normals[Index * 2 + 1] = -ViewForward;
    Strips.UVs[Index * 2] = FVector2D(Along, 0.0);
    Strips.UVs[Index * 2 + 1] = FVector2D(Along, 1.0);
  }
}

void EndFrame(FCyberlaneFxRuntime& Runtime) {
  FStrips* Strips = Runtime.FindPart<FStrips>();
  if (!Strips) return;
  for (int32 Index = Strips->Asked; Index < Strips->Drawn.Num(); ++Index) {
    FDrawnStrip& Strip = Strips->Drawn[Index];
    if (!Strip.bShown) continue;
    Strip.bShown = false;
    if (UProceduralMeshComponent* Mesh = Strip.Mesh.Get()) Mesh->SetVisibility(false);
  }
  Strips->Asked = 0;
}
}  // namespace CyberlaneFxStrips

void FCyberlaneFxRuntime::Strip(const FCyberlaneFxStrip& Asked, TConstArrayView<FVector> Path) {
  using namespace CyberlaneFxStrips;
  static const FName T(TEXT("T")), P1(TEXT("P1")), Intensity(TEXT("Intensity")), Mode(TEXT("Mode")), Team(TEXT("Team")), Accent(TEXT("Accent")),
      Extra(TEXT("Extra"));
  ACyberlaneFxSparks* Owner = SparkPool.Get();
  UMaterialInterface* Material = CyberlaneFxMeshPools(*this).Material(Asked.Pool);
  FVector Eye;
  FQuat Camera;
  if (Path.Num() < 2 || !Owner || !Material || !View(Eye, Camera)) return;
  FStrips& Strips = Part<FStrips>();
  if (Strips.Asked >= MostStrips) {
    if (!Strips.bSaidFull) UE_LOG(LogCyberlaneFx, Warning, TEXT("CYBERLANE fx: more than %d strips in one frame; the rest is not drawn"), MostStrips);
    Strips.bSaidFull = true;
    return;
  }
  if (Strips.Asked == Strips.Drawn.Num()) Strips.Drawn.AddDefaulted();
  // A component that last drew with this material is taken before another, so that its material instance serves again.
  for (int32 Index = Strips.Asked; Index < Strips.Drawn.Num(); ++Index) {
    if (Strips.Drawn[Index].SurfaceOf.Get() != Material) continue;
    if (Index != Strips.Asked) Strips.Drawn.Swap(Index, Strips.Asked);
    break;
  }
  FDrawnStrip& Drawn = Strips.Drawn[Strips.Asked++];
  UProceduralMeshComponent* Mesh = Drawn.Mesh.Get();
  if (!Mesh) {
    Mesh = MakeMesh(Strips, *Owner);
    Drawn = FDrawnStrip();
    Drawn.Mesh = Mesh;
  }
  UMaterialInstanceDynamic* Surface = Drawn.Surface.Get();
  if (!Surface || Drawn.SurfaceOf.Get() != Material) {
    Surface = UMaterialInstanceDynamic::Create(Material, Mesh);
    Mesh->SetMaterial(0, Surface);
    Drawn.Surface = Surface;
    Drawn.SurfaceOf = Material;
  }
  const int32 Priority = CyberlaneFxSortPriority(Asked.Order.Get(CyberlaneFxOrder::SocketTrails));
  if (Drawn.Priority != Priority) {
    Drawn.Priority = Priority;
    Mesh->SetTranslucentSortPriority(Priority);
  }
  Surface->SetScalarParameterValue(T, Asked.T);
  Surface->SetScalarParameterValue(P1, Asked.P1);
  Surface->SetScalarParameterValue(Intensity, Asked.Intensity);
  Surface->SetScalarParameterValue(Mode, Asked.Mode);
  Surface->SetVectorParameterValue(Team, Asked.Team);
  Surface->SetVectorParameterValue(Accent, Asked.Accent);
  Surface->SetVectorParameterValue(Extra, FLinearColor(Asked.Extra.X, Asked.Extra.Y, Asked.Extra.Z, Asked.Extra.W));
  // A path of more points than a strip has is drawn through its last ones (the newest of a trail).
  Write(Strips, Path.Right(MostPoints), Asked.HalfWidth, Camera.GetForwardVector());
  Mesh->UpdateMeshSection_LinearColor(0, Strips.Vertices, Strips.Normals, Strips.UVs, Strips.NoColours, Strips.NoTangents, false);
  if (!Drawn.bShown) {
    Drawn.bShown = true;
    Mesh->SetVisibility(true);
  }
}
