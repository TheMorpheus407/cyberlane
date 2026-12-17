// The flat shapes on the road for Programs and aim: line, cone, circle, ring, target, range, bolt, shield. Immediate
// mode: what is drawn in a frame is asked for in that frame (Draw), plus flashes that outlive it (Flash). Each item
// is one instanced quad on the ground whose picture is the distance field of Shaders/Shared/Holograms.ush.
// Written from docs/unreal/modules/Fx.md, section 5, and fx/shared.md, "Holograms.{h,cpp}" (Layers, Style, Shapes,
// the quad margins, Flash). Browser reference: holograms.ts:1-417 (the look is holoPatterns.ts, now the shader's).
// Not built here: the "fallen rim", the warn layer's second pass over a fallen Operative's body; it needs the
// bodies' stencil, which no module writes yet.
#include "Runtime/Holograms.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Runtime/DrawOrder.h"
#include "Runtime/FxLog.h"

namespace CyberlaneFxHologramsFile {

using EKind = ECyberlaneHoloKind;
constexpr double CentimetresPerMetre = 100.0;
constexpr double FlashSeconds = 0.250;
constexpr float DrawOpacity = 0.7f;          // the default opacity of Draw
constexpr float FlashOpacity = 1.f;          // and of Flash
constexpr float ZoneMargin = 0.75f;          // quad margin around line, cone, circle, ring
constexpr float HexCorner = 1.1547f;         // a hexagon's corner radius per apothem

constexpr double MinDirectionLength = 1.e-6;
constexpr int32 InlineDrawCount = 64;
constexpr int32 InlineFlashCount = 16;
const FTransform HiddenTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);

// The engine's plane: one metre across in its XY plane, centred. An instance's scale is its size in metres.
constexpr TCHAR PlanePath[] = TEXT("/Engine/BasicShapes/Plane.Plane");
// The material Build/make_fx_materials.py makes of Shaders/Shared/Holograms.ush.
constexpr TCHAR MaterialPath[] = TEXT("/Game/Fx/M_SharedHolograms.M_SharedHolograms");

enum class ELayer : uint8 { Range, Zone, Mark, Warn, Count };
struct FLayerSpec {
  float Height;  // metres above the road
  float Order;
  int32 StartCapacity;
};
// range 0.07 m, order 4; zone 0.05 m, 4.5; mark 0.10 m, 5.5; warn 0.09 m, 8: all below the mesh pools.
constexpr FLayerSpec LayerSpecs[] = {{0.07f, 4.f, 16}, {0.05f, 4.5f, 64}, {0.10f, 5.5f, 64}, {0.09f, 8.f, 16}};
constexpr float BoltLayerHeight = 0.1f;  // a bolt is lifted by its height minus this above its layer

// The per-instance floats of the effect materials (Fx.md 5.2), as Holograms.ush reads an item from them.
namespace CustomData {
constexpr int32 FlashAmount = 0;  // T
constexpr int32 Progress = 1;     // P1
constexpr int32 Opacity = 2;      // Intensity
constexpr int32 Kind = 3;         // Mode
constexpr int32 R = 4;            // Extra.x: length or radius
constexpr int32 W = 5;            // Extra.y: half width or inner radius
constexpr int32 H = 6;            // Extra.z: head length or half angle
constexpr int32 Flags = 7;        // Extra.w: 1 warn + 2 invalid
constexpr int32 Red = 8;          // Team
constexpr int32 Green = 9;
constexpr int32 Blue = 10;
constexpr int32 Look = 11;  // Accent.x
constexpr int32 DirX = 12;  // Accent.yz: +u
constexpr int32 DirY = 13;
constexpr int32 MapX = 14;  // Size.xy: the shape's point in map metres
constexpr int32 MapY = 15;
constexpr int32 FloatCount = 17;
}  // namespace CustomData
constexpr float WarnFlag = 1.f, InvalidFlag = 2.f;

/** One item as it is drawn: its floats, and the quad around it in the shape's frame (metres). */
struct FItem {
  float Data[CustomData::FloatCount] = {};
  FVector2D At = FVector2D::ZeroVector;  // Unreal centimetres
  FVector2D Direction = FVector2D(1, 0);
  float Back = 0.f, Front = 0.f, Side = 0.f;  // the quad reaches from Back to Front along +u and Side to each side
  float Height = 0.f;
  ELayer Layer = ELayer::Zone;
  double Born = 0.0;

  FTransform Transform() const {
    const FVector2D Centre = At + Direction * ((Back + Front) * 0.5f * CentimetresPerMetre);
    const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X));
    return FTransform(FRotator(0.0, Yaw, 0.0), FVector(Centre, Height * CentimetresPerMetre), FVector(Front - Back, 2.f * Side, 1.f));
  }
};

/** The limits of "Shapes" and the quad margins, applied on entry. */
bool Prepare(const FCyberlaneHoloShape& Shape, const FCyberlaneHoloStyle& Style, float DefaultOpacity, FItem& Item) {
  if (!FMath::IsFinite(Shape.At.X) || !FMath::IsFinite(Shape.At.Y)) return false;
  // A cone of 359.5 degrees or more is drawn as a circle of its range.
  const bool bFullCone = Shape.Kind == EKind::Cone && Shape.AngleDegrees >= 359.5f;
  const EKind K = bFullCone ? EKind::Circle : Shape.Kind;
  const float Radius = Shape.Radius / CentimetresPerMetre;
  const float Length = Shape.Length / CentimetresPerMetre;
  const float HalfWidth = Shape.Width / (2.0 * CentimetresPerMetre);
  float ShapeR = FMath::Max(0.1f, Radius), ShapeW = 0.f, ShapeH = 0.f;
  Item.At = FVector2D(Shape.At.X, Shape.At.Y);
  // A shape without a direction uses u = map +x.
  if (K == EKind::Line || K == EKind::Cone || K == EKind::Bolt) {
    const double DirectionLength = Shape.Dir.Size();
    if (FMath::IsFinite(DirectionLength) && DirectionLength > MinDirectionLength) {
      Item.Direction = Shape.Dir / DirectionLength;
    }
  }
  bool bCentred = true;
  switch (K) {
    case EKind::Line:
      ShapeR = FMath::Max(0.1f, Length);
      ShapeW = FMath::Max(0.03f, HalfWidth);
      ShapeH = FMath::Min(1.6f * ShapeW, 0.35f * ShapeR);
      Item.Back = -ZoneMargin;
      Item.Front = ShapeR + ZoneMargin;
      Item.Side = ShapeW + ZoneMargin;
      bCentred = false;
      break;
    case EKind::Cone:
      ShapeH = FMath::DegreesToRadians(FMath::Max(1.f, Shape.AngleDegrees) * 0.5f);
      Item.Back = FMath::Min(0.f, ShapeR * FMath::Cos(ShapeH)) - ZoneMargin;
      Item.Front = ShapeR + ZoneMargin;
      Item.Side = (ShapeH >= UE_HALF_PI ? ShapeR : ShapeR * FMath::Sin(ShapeH)) + ZoneMargin;
      bCentred = false;
      break;
    case EKind::Circle:
      if (!bFullCone) ShapeR = FMath::Max(0.05f, Radius);
      Item.Side = ShapeR + ZoneMargin;
      break;
    case EKind::Ring:
      ShapeW = FMath::Max(0.f, FMath::Min(static_cast<float>(Shape.Inner / CentimetresPerMetre), Radius));
      ShapeR = FMath::Max(ShapeW + 0.05f, Radius);
      Item.Side = ShapeR + ZoneMargin;
      break;
    case EKind::Target:
      Item.Layer = ELayer::Mark;
      Item.Side = (ShapeR + 0.32f) * 1.8f + 0.35f;
      break;
    case EKind::Range:
      Item.Layer = ELayer::Range;
      ShapeR = FMath::Max(0.2f, Radius);
      Item.Side = ShapeR + 0.35f;
      break;
    case EKind::Bolt:
      Item.Layer = ELayer::Mark;
      ShapeW = FMath::Max(0.04f, HalfWidth);
      // The tail's length; a negative travel means no limit.
      ShapeR = 0.55f + 2.5f * ShapeW;
      if (Length >= 0.f) ShapeR = FMath::Min(ShapeR, 0.12f + Length);
      Item.Back = -ShapeR - 0.4f;
      Item.Front = 2.2f * ShapeW + 0.4f;
      Item.Side = ShapeW + 0.45f;
      bCentred = false;
      break;
    case EKind::Shield:
      Item.Layer = ELayer::Mark;
      Item.Side = HexCorner * ShapeR + 0.4f;
      break;
  }
  if (bCentred) {
    Item.Back = -Item.Side;
    Item.Front = Item.Side;
  }
  // Anything with the warn style is of the warn layer, whatever its kind.
  if (Style.bWarn) Item.Layer = ELayer::Warn;
  Item.Height = LayerSpecs[static_cast<int32>(Item.Layer)].Height;
  if (K == EKind::Bolt) Item.Height += FMath::Max(0.0, Shape.Height / CentimetresPerMetre - BoltLayerHeight);

  Item.Data[CustomData::Kind] = static_cast<float>(K);
  Item.Data[CustomData::R] = ShapeR;
  Item.Data[CustomData::W] = ShapeW;
  Item.Data[CustomData::H] = ShapeH;
  Item.Data[CustomData::Flags] = (Style.bWarn ? WarnFlag : 0.f) + (Style.bInvalid ? InvalidFlag : 0.f);
  Item.Data[CustomData::Red] = Style.Colour.R;
  Item.Data[CustomData::Green] = Style.Colour.G;
  Item.Data[CustomData::Blue] = Style.Colour.B;
  Item.Data[CustomData::Look] = static_cast<float>(Style.Look);
  Item.Data[CustomData::DirX] = Item.Direction.X;
  Item.Data[CustomData::DirY] = Item.Direction.Y;
  Item.Data[CustomData::MapX] = Item.At.X / CentimetresPerMetre;
  Item.Data[CustomData::MapY] = Item.At.Y / CentimetresPerMetre;
  Item.Data[CustomData::Opacity] = Style.Opacity < 0.f ? DefaultOpacity : FMath::Clamp(Style.Opacity, 0.f, 1.f);
  Item.Data[CustomData::Progress] = Style.Progress < 0.f ? -1.f : FMath::Min(Style.Progress, 1.f);
  return true;
}

/** Each frame occupies the first Used instances. Hidden slots stay available for reuse. */
struct FLayer {
  TWeakObjectPtr<UInstancedStaticMeshComponent> Mesh;
  int32 Capacity = 0;
  int32 Used = 0;
  int32 PreviouslyUsed = 0;

  void Submit(const FItem& Item) {
    UInstancedStaticMeshComponent* Component = Mesh.Get();
    if (!Component) return;
    if (Used == Capacity) {
      // A full layer doubles its capacity.
      Component->PreAllocateInstancesMemory(Capacity);
      Capacity *= 2;
    }
    const FTransform Transform = Item.Transform();
    if (Used < Component->GetInstanceCount()) {
      Component->UpdateInstanceTransform(Used, Transform, true, false, true);
    } else {
      Component->AddInstance(Transform, true);
    }
    Component->SetCustomData(Used, MakeArrayView(Item.Data), false);
    ++Used;
  }

  void Finish() {
    if (UInstancedStaticMeshComponent* Component = Mesh.Get()) {
      for (int32 Index = Used; Index < PreviouslyUsed; ++Index) {
        Component->UpdateInstanceTransform(Index, HiddenTransform, false, false, true);
      }
      if (Used > 0 || PreviouslyUsed > 0) {
        Component->UpdateBounds();
        Component->MarkRenderTransformDirty();
      }
      if ((Used == 0) != (PreviouslyUsed == 0)) {
        Component->SetVisibility(Used != 0);
      }
    }
    PreviouslyUsed = Used;
    Used = 0;
  }
};

}  // namespace CyberlaneFxHologramsFile

/** The four layers of one runtime, with what was asked since the last Step and the live flashes. */
struct FCyberlaneFxHolograms::FLayers {
  using FItem = CyberlaneFxHologramsFile::FItem;
  using FLayer = CyberlaneFxHologramsFile::FLayer;
  using ELayer = CyberlaneFxHologramsFile::ELayer;
  TArray<FItem, TInlineAllocator<CyberlaneFxHologramsFile::InlineDrawCount>> Draws;
  TArray<FItem, TInlineAllocator<CyberlaneFxHologramsFile::InlineFlashCount>> Flashes;  // grows as needed
  FLayer Layers[static_cast<int32>(ELayer::Count)];
  bool bBuilt = false;

  /** The components belong to the runtime's spark actor, so they go with its world. */
  void Build(AActor& Owner) {
    using namespace CyberlaneFxHologramsFile;
    bBuilt = true;
    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, PlanePath);
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, MaterialPath, nullptr, LOAD_NoWarn);
    if (!Plane || !Material) {
      UE_LOG(LogCyberlaneFx, Warning, TEXT("CYBERLANE fx: holograms are not drawn, %s is missing"), Plane ? MaterialPath : PlanePath);
      return;
    }
    for (int32 Index = 0; Index < static_cast<int32>(ELayer::Count); ++Index) {
      const FLayerSpec& Spec = LayerSpecs[Index];
      UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(&Owner);
      Owner.AddInstanceComponent(Mesh);
      Mesh->SetMobility(EComponentMobility::Movable);
      Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
      Mesh->SetGenerateOverlapEvents(false);
      Mesh->SetCanEverAffectNavigation(false);
      Mesh->SetCastShadow(false);
      Mesh->bAffectDistanceFieldLighting = false;
      Mesh->bAffectDynamicIndirectLighting = false;
      // Instances live anywhere on the map while the owning actor stays at the origin; never cull a layer on its origin bounds.
      Mesh->SetBoundsScale(100000.f);
      Mesh->SetStaticMesh(Plane);
      Mesh->SetMaterial(0, Material);
      Mesh->SetTranslucentSortPriority(CyberlaneFxSortPriority(Spec.Order));
      Mesh->SetNumCustomDataFloats(CustomData::FloatCount);
      Mesh->RegisterComponent();
      Mesh->PreAllocateInstancesMemory(Spec.StartCapacity);
      Mesh->SetVisibility(false);
      Layers[Index].Mesh = Mesh;
      Layers[Index].Capacity = Spec.StartCapacity;
    }
  }

  void Submit(const FItem& Item) { Layers[static_cast<int32>(Item.Layer)].Submit(Item); }
};

FCyberlaneFxHolograms::FCyberlaneFxHolograms() : Layers(MakeUnique<FLayers>()) {}
FCyberlaneFxHolograms::~FCyberlaneFxHolograms() = default;

FCyberlaneFxHolograms& CyberlaneFxHolograms(FCyberlaneFxRuntime& Runtime) {
  FCyberlaneFxHolograms& Mine = Runtime.Part<FCyberlaneFxHolograms>();
  if (!Mine.Layers->bBuilt) Mine.Layers->Build(Runtime.Sparks());
  return Mine;
}

void FCyberlaneFxHolograms::Draw(const FCyberlaneHoloShape& Shape, const FCyberlaneHoloStyle& Style) {
  using namespace CyberlaneFxHologramsFile;
  FItem Item;
  if (Prepare(Shape, Style, DrawOpacity, Item)) Layers->Draws.Add(Item);
}

void FCyberlaneFxHolograms::Flash(double Now, const FCyberlaneHoloShape& Shape, const FCyberlaneHoloStyle& Style) {
  using namespace CyberlaneFxHologramsFile;
  FItem Item;
  if (!Prepare(Shape, Style, FlashOpacity, Item)) return;
  Item.Born = Now;
  Layers->Flashes.Add(Item);
}

void FCyberlaneFxHolograms::Step(double Now) {
  using namespace CyberlaneFxHologramsFile;
  FLayers& Mine = *Layers;
  for (const FItem& Item : Mine.Draws) Mine.Submit(Item);
  Mine.Draws.Reset();
  Mine.Flashes.RemoveAll([Now](const FItem& Item) { return Now - Item.Born >= FlashSeconds || Item.Born - Now > FlashSeconds; });
  for (FItem Item : Mine.Flashes) {
    const double Age = FMath::Max(0.0, Now - Item.Born);
    // k = 1 - age / 250 ms: the item is drawn with opacity x k^0.7 and flash = k.
    const float K = 1.f - static_cast<float>(Age / FlashSeconds);
    Item.Data[CustomData::Opacity] *= FMath::Pow(K, 0.7f);
    Item.Data[CustomData::FlashAmount] = K;
    Mine.Submit(Item);
  }
  for (FLayer& Layer : Mine.Layers) Layer.Finish();
}
