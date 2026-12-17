// The effect runtime's mesh pools: one instanced component per registered pool, each a fixed number of instances of
// the pool's unit shape with its material. Emit takes a slot (same tag, else free, else oldest); Step ends, moves and
// writes every live instance's transform and its 17 floats for the material glue (Build/make_fx_materials.py).
// docs/unreal/modules/Fx.md, sections 5.1 and 5.2; fx/shared.md, "MeshPools.{h,cpp}".
// Browser reference: sudoFx/meshEngine.ts:83-92, 183-337, instancedShader.ts, fxKit.ts.
#include "Runtime/MeshPools.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CyberlaneFxPoolRegistry.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "MeshDescription.h"
#include "Runtime/DrawOrder.h"
#include "Runtime/FxLog.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"

namespace CyberlaneFxMeshPoolsFile {
constexpr double MetresPerCentimetre = 0.01;  // the material's Size is metres, a transform's scale centimetres
constexpr int32 InstanceFloats = 17;          // Fx.md 5.2, "The instance layout"
constexpr float ShortestLife = 0.04f;
constexpr double ShaderTimeWraps = 600.0;     // shader time = effect clock mod 600 s
const FTransform Unseen(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);

// The pool's mesh, made once from the registered unit shape by the engine's own build. Vertices are shared as the
// shape lists them, so the normals are the smooth vertex normals the sheets ask for.
UStaticMesh* BuildMesh(UObject* Outer, const FCyberlaneFxShape& Shape, UMaterialInterface* Material) {
  const int32 Count = Shape.Positions.Num();
  if (Count == 0 || Shape.UVs.Num() != Count || Shape.Triangles.IsEmpty() || Shape.Triangles.Num() % 3 != 0) return nullptr;
  for (int32 Index : Shape.Triangles) {
    if (!Shape.Positions.IsValidIndex(Index)) return nullptr;
  }

  static const FName SlotName(TEXT("Fx"));
  FMeshDescription Description;
  FStaticMeshAttributes Attributes(Description);
  Attributes.Register();
  Description.ReserveNewVertices(Count);
  Description.ReserveNewVertexInstances(Count);
  Description.ReserveNewTriangles(Shape.Triangles.Num() / 3);
  TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
  TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
  TArray<FVertexInstanceID> Corners;
  Corners.Reserve(Count);
  for (int32 Index = 0; Index < Count; ++Index) {
    const FVertexID Vertex = Description.CreateVertex();
    Positions[Vertex] = Shape.Positions[Index];
    const FVertexInstanceID Corner = Description.CreateVertexInstance(Vertex);
    UVs.Set(Corner, 0, Shape.UVs[Index]);
    Corners.Add(Corner);
  }
  const FPolygonGroupID Group = Description.CreatePolygonGroup();
  Attributes.GetPolygonGroupMaterialSlotNames()[Group] = SlotName;
  for (int32 Index = 0; Index < Shape.Triangles.Num(); Index += 3) {
    const int32 A = Shape.Triangles[Index], B = Shape.Triangles[Index + 1], C = Shape.Triangles[Index + 2];
    if (A == B || B == C || A == C) continue;
    Description.CreateTriangle(Group, {Corners[A], Corners[B], Corners[C]});
  }
  FStaticMeshOperations::ComputeTriangleTangentsAndNormals(Description);
  FStaticMeshOperations::ComputeTangentsAndNormals(Description, EComputeNTBsFlags::Normals | EComputeNTBsFlags::Tangents | EComputeNTBsFlags::WeightedNTBs);

  UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
  Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, SlotName));
  UStaticMesh::FBuildMeshDescriptionsParams Params;
  Params.bMarkPackageDirty = false;
  Params.bBuildSimpleCollision = false;
  Params.bCommitMeshDescription = false;
  Params.bFastBuild = true;
  return Mesh->BuildFromMeshDescriptions({&Description}, Params) ? Mesh : nullptr;
}

// The turn of an instance from the sheet's three angles (CyberlaneFxRot): three.js applies R_y(yaw) R_x(pitch)
// R_z(roll) to a shape with x side, y up, z forward. With the shape's forward on Unreal Y and its up on Z (a swap
// of two axes, so every turn changes its sense): the roll about Y first, then the pitch about X, then the yaw about
// the vertical, which Rot.Yaw already carries in Unreal's sense.
FQuat SheetTurn(double YawRadians, double PitchRadians, double RollRadians) {
  return FQuat(FVector::ZAxisVector, YawRadians) * FQuat(FVector::XAxisVector, -PitchRadians) * FQuat(FVector::YAxisVector, -RollRadians);
}

// A card to the camera: the shape's side (X) on the camera's right, its up (Z) on the camera's up.
const FQuat CardToCamera = FRotationMatrix::MakeFromXZ(FVector::YAxisVector, FVector::ZAxisVector).ToQuat();
}  // namespace CyberlaneFxMeshPoolsFile

void FCyberlaneFxMeshPools::Drop() {
  for (TPair<FName, FPool>& Pair : Pools) {
    if (UInstancedStaticMeshComponent* Component = Pair.Value.Component.Get()) Component->DestroyComponent();
  }
  Pools.Reset();
  LiveCount = 0;
}

void FCyberlaneFxMeshPools::ReportMissing(FName Pool) {
  bool bKnown = false;
  Missing.Add(Pool, &bKnown);
  if (!bKnown) UE_LOG(LogCyberlaneFx, Warning, TEXT("CYBERLANE fx: the pool '%s' is not built (not registered, no shape, or its material is missing)"), *Pool.ToString());
}

void FCyberlaneFxMeshPools::Build(FCyberlaneFxRuntime& Runtime, TConstArrayView<FName> Figures) {
  using namespace CyberlaneFxMeshPoolsFile;
  Drop();
  Missing.Reset();
  ACyberlaneFxSparks* Owner = &Runtime.Sparks();
  if (!IsValid(Owner)) return;
  Collection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Fx/MPC_FxFigures.MPC_FxFigures"), nullptr, LOAD_NoWarn);

  static const FName Shared(TEXT("shared"));
  const FCyberlaneFxPoolRegistry& Registry = CyberlaneFxPoolRegistry();
  for (FName Id : Registry.Ids()) {
    FString Figure, PoolName;
    if (!Id.ToString().Split(TEXT(":"), &Figure, &PoolName)) continue;
    const FName Kit(*Figure);
    if (Kit != Shared && !Figures.Contains(Kit)) continue;
    const FCyberlaneFxPoolEntry* Entry = Registry.Find(Id);
    if (!Entry || Entry->Count <= 0 || !Entry->Shape) {
      ReportMissing(Id);
      continue;
    }
    // Fx.md 5.3: the material of Shaders/<Kit>/<Pool>.ush is /Game/Fx/M_<Kit><Pool>.
    const FString Asset = TEXT("M_") + Entry->Shader.Replace(TEXT("/"), TEXT(""));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *(TEXT("/Game/Fx/") + Asset + TEXT(".") + Asset), nullptr, LOAD_NoWarn);
    FCyberlaneFxShape Shape;
    Entry->Shape(Shape);
    UStaticMesh* Mesh = Material ? BuildMesh(Owner, Shape, Material) : nullptr;
    if (!Mesh) {
      ReportMissing(Id);
      continue;
    }
    UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Owner, NAME_None, RF_Transient);
    Owner->AddInstanceComponent(Component);
    Component->SetMobility(EComponentMobility::Movable);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetGenerateOverlapEvents(false);
    Component->SetCanEverAffectNavigation(false);
    Component->SetCastShadow(false);
    Component->bAffectDistanceFieldLighting = false;
    Component->bAffectDynamicIndirectLighting = false;
    Component->SetTranslucentSortPriority(CyberlaneFxSortPriority(Entry->Order));
    Component->SetStaticMesh(Mesh);
    Component->SetMaterial(0, Material);
    Component->SetNumCustomDataFloats(InstanceFloats);
    // Instances live anywhere on the map while the owning actor stays at the origin; never cull a pool on its origin bounds.
    Component->SetBoundsScale(100000.f);
    Component->RegisterComponent();
    TArray<FTransform> Hidden;
    Hidden.Init(Unseen, Entry->Count);
    Component->AddInstances(Hidden, false, true, false);
    Component->SetVisibility(false);

    FPool& Pool = Pools.Add(Id);
    Pool.Component = Component;
    Pool.Material = Material;
    Pool.bGroundFade = Entry->bGroundFade;
    Pool.Slots.SetNum(Entry->Count);
  }
  UE_LOG(LogCyberlaneFx, Display, TEXT("CYBERLANE fx: %d pools built for %d figures (%d of the registry's are not built)"), Pools.Num(), Figures.Num(),
         Missing.Num());
}

void FCyberlaneFxMeshPools::Emit(double Now, const FCyberlaneFxMesh& Mesh, int32 Tag) {
  FPool* Pool = Pools.Find(Mesh.Pool);
  if (!Pool) {
    ReportMissing(Mesh.Pool);
    return;
  }
  // The same tag; else the first slot that is not live; else the live slot with the earliest birth.
  FInstance* Free = nullptr;
  FInstance* Oldest = nullptr;
  FInstance* Chosen = nullptr;
  for (FInstance& Slot : Pool->Slots) {
    if (!Slot.bInUse || Now >= Slot.Birth + Slot.Mesh.Life) {
      if (!Free) Free = &Slot;
      continue;
    }
    if (Tag != 0 && Slot.Tag == Tag) {
      Chosen = &Slot;
      break;
    }
    if (!Oldest || Slot.Birth < Oldest->Birth) Oldest = &Slot;
  }
  if (!Chosen) Chosen = Free ? Free : Oldest;
  if (!Chosen) return;
  const bool bRefreshed = Chosen->bInUse && Tag != 0 && Chosen->Tag == Tag;
  const FVector Anchor = bRefreshed ? Chosen->Anchor : Mesh.AnchorStart.Get(FVector::ZeroVector);
  Chosen->Mesh = Mesh;
  Chosen->Mesh.Life = FMath::Max(CyberlaneFxMeshPoolsFile::ShortestLife, Mesh.Life);
  Chosen->Tag = Tag;
  Chosen->Birth = Now + Mesh.Delay;
  Chosen->Anchor = Anchor;
  Chosen->bInUse = true;
}

int32 FCyberlaneFxMeshPools::Step(double Now, float Budget, const FCyberlaneFxRuntime& Runtime) {
  using namespace CyberlaneFxMeshPoolsFile;
  LiveCount = 0;
  UWorld* World = Runtime.World();
  if (!World) return 0;
  FVector Eye = FVector::ZeroVector;
  FQuat Camera = FQuat::Identity;
  const bool bHasView = Runtime.View(Eye, Camera);
  const FVector CameraForward = Camera.GetForwardVector();
  const float IntensityScale = 0.72f + 0.28f * Budget;

  if (UMaterialParameterCollection* Figures = Collection.Get()) {
    static const FName TimeName(TEXT("Time"));
    if (UMaterialParameterCollectionInstance* Instance = World->GetParameterCollectionInstance(Figures)) {
      Instance->SetScalarParameterValue(TimeName, static_cast<float>(FMath::Fmod(Now, ShaderTimeWraps)));
    }
  }

  for (TPair<FName, FPool>& Pair : Pools) {
    FPool& Pool = Pair.Value;
    UInstancedStaticMeshComponent* Component = Pool.Component.Get();
    if (!Component) continue;
    Drawn.Reset();
    for (int32 Index = 0; Index < Pool.Slots.Num(); ++Index) {
      FInstance& Slot = Pool.Slots[Index];
      if (!Slot.bInUse) continue;
      const FCyberlaneFxMesh& M = Slot.Mesh;
      const double Elapsed = Now - Slot.Birth;
      if (Elapsed < 0.0) continue;  // delayed: it does not exist before its time (Fx.md 5.2)
      const float T = static_cast<float>(Elapsed / M.Life);
      if (T >= 1.f) {
        Slot.bInUse = false;
        continue;
      }
      ++LiveCount;

      FVector At = M.At + M.Velocity * Elapsed;
      if (M.AnchorUnit != cl::view::kNoEntity) {
        FVector Socket;
        if (Runtime.Socket(M.AnchorUnit, M.AnchorSocket, Socket)) Slot.Anchor = Socket;
        At += Slot.Anchor;
      }
      const float E = 1.f - FMath::Pow(1.f - T, M.Ease);
      FVector Scale = FMath::Lerp(M.Scale0, M.Scale1.Get(M.Scale0), static_cast<double>(E));
      const double Roll = FMath::DegreesToRadians(M.Rot.Roll + M.Spin.Roll * Elapsed);
      FQuat Turn;
      if (M.Aim.IsSet()) {
        const FVector D = M.Aim.GetValue() - At;
        Turn = SheetTurn(FMath::Atan2(-D.X, D.Y), -FMath::Atan2(D.Z, D.Size2D()), Roll);
        Scale.Y *= D.Size() * MetresPerCentimetre;
      } else if (M.bBillboard) {
        if (!bHasView) continue;
        if (M.Axis.IsSet()) {
          // A ribbon: its length stays on the axis, its width turns to the eye; seen end-on it takes the camera's right.
          const FVector Along = M.Axis.GetValue().GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector);
          FVector Across = FVector::CrossProduct((At - Eye).GetSafeNormal(UE_SMALL_NUMBER, CameraForward), Along);
          if (!Across.Normalize()) Across = Camera.GetRightVector();
          Turn = FRotationMatrix::MakeFromXZ(Along, Across).ToQuat();
        } else {
          Turn = Camera * FQuat(FVector::XAxisVector, Roll) * CardToCamera;
        }
      } else {
        Turn = SheetTurn(FMath::DegreesToRadians(M.Rot.Yaw + M.Spin.Yaw * Elapsed), FMath::DegreesToRadians(M.Rot.Pitch + M.Spin.Pitch * Elapsed), Roll);
      }
      FDrawn& Entry = Drawn.AddDefaulted_GetRef();
      Entry.Slot = Index;
      Entry.T = T;
      Entry.DistanceSquared = FVector::DistSquared(Eye, At);
      Entry.Transform = FTransform(Turn, At, Scale);
    }

    const int32 Count = Drawn.Num();
    if (Count == 0 && Pool.Shown == 0) continue;
    // Within a pool the instances are drawn in their order: back to front.
    Drawn.Sort([](const FDrawn& A, const FDrawn& B) { return A.DistanceSquared == B.DistanceSquared ? A.Slot < B.Slot : A.DistanceSquared > B.DistanceSquared; });
    const int32 Written = FMath::Max(Count, Pool.Shown);
    Transforms.Reset(Written);
    Floats.Reset(Count * InstanceFloats);
    for (const FDrawn& Entry : Drawn) {
      const FCyberlaneFxMesh& M = Pool.Slots[Entry.Slot].Mesh;
      const FVector Scale = Entry.Transform.GetScale3D() * MetresPerCentimetre;
      // A ground-fade pool gets its fade where the others get Mode: 1 until t = 0.583, then linearly to 0, times the budget.
      const float Fourth = Pool.bGroundFade ? FMath::Min(1.f, (1.f - Entry.T) * 2.4f) * Budget : M.Mode;
      Transforms.Add(Entry.Transform);
      Floats.Append({Entry.T, M.P1, M.Intensity * IntensityScale, Fourth, M.Extra.X, M.Extra.Y, M.Extra.Z, M.Extra.W, M.Team.R, M.Team.G, M.Team.B, M.Accent.R,
                     M.Accent.G, M.Accent.B, static_cast<float>(FMath::Abs(Scale.X)), static_cast<float>(FMath::Abs(Scale.Y)),
                     static_cast<float>(FMath::Abs(Scale.Z))});
    }
    // What was drawn last frame and is not any more keeps its instance, without a size.
    for (int32 Index = Count; Index < Written; ++Index) Transforms.Add(Unseen);
    Component->BatchUpdateInstancesTransforms(0, MakeArrayView(Transforms), true, false, true);
    if (Count > 0) Component->SetCustomData(0, Count - 1, MakeArrayView(Floats), false);
    if ((Count == 0) != (Pool.Shown == 0)) Component->SetVisibility(Count != 0);
    Pool.Shown = Count;
  }
  return LiveCount;
}

int32 FCyberlaneFxMeshPools::Warm(bool bOn, const FVector& At) {
  using namespace CyberlaneFxMeshPoolsFile;
  for (TPair<FName, FPool>& Entry : Pools) {
    FPool& Pool = Entry.Value;
    UInstancedStaticMeshComponent* Component = Pool.Component.Get();
    // A pool that draws an effect is warm already and keeps its instances.
    if (!Component || Pool.Shown > 0 || Pool.Slots.Num() == 0) continue;
    Component->UpdateInstanceTransform(0, bOn ? FTransform(FQuat::Identity, At, FVector(0.01)) : Unseen, true, true, true);
    if (bOn) {
      TArray<float, TInlineAllocator<InstanceFloats>> Zero;
      Zero.Init(0.f, InstanceFloats);
      Component->SetCustomData(0, 0, MakeArrayView(Zero), false);
    }
    Component->SetVisibility(bOn);
  }
  return Pools.Num();
}

UMaterialInterface* FCyberlaneFxMeshPools::Material(FName Pool) const {
  const FPool* Built = Pools.Find(Pool);
  return Built ? Built->Material.Get() : nullptr;
}
