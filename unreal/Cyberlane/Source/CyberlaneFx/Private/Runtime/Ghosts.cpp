// Frozen-pose afterimages of a figure: three at once in turn (two per look of a kit's own), each a copy of the body
// as it is posed in the frame it is asked for, drawn with the hologram of Shaders/Shared/Ghost.ush or, with a Look,
// the material that name gives ("lux:afterimage" is /Game/Fx/M_LuxAfterimage), and gone after its life.
// docs/unreal/modules/Fx.md, section 5; fx/shared.md, "Ghosts.cpp".
// Browser reference: sudoFx/ghostSnapshot.ts:7-198 (the copy), sudoFx/shaders.ts:267-297 (the look, now the shader's).
// The copy is the engine's: a poseable mesh component per piece of the body gets the piece's bones as they stand,
// in one write, and is skinned on the GPU like the body (the browser copied vertices and thinned them above 141,000).
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "CyberlaneFiguresSubsystem.h"
#include "CyberlaneFxRuntime.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Runtime/DrawOrder.h"
#include "Runtime/FxLog.h"

namespace CyberlaneFxGhosts {
constexpr int32 GhostsAtOnce = 3;
constexpr int32 GhostsAtOncePerLook = 2;

/** One afterimage: the pieces of the copied body and the material they share. */
struct FGhost {
  TArray<TWeakObjectPtr<UPoseableMeshComponent>, TInlineAllocator<8>> Pieces;
  TWeakObjectPtr<UMaterialInstanceDynamic> Surface;
  double Born = 0.0;
  float Life = 0.f;  // 0: not shown

  void Hide() {
    for (const TWeakObjectPtr<UPoseableMeshComponent>& Piece : Pieces) {
      if (UPoseableMeshComponent* Component = Piece.Get()) Component->SetVisibility(false);
    }
    Life = 0.f;
  }
};

/** The afterimages of one look, used in turn: the next one overwrites the oldest, live or not. */
struct FGhostsOfLook {
  TArray<FGhost, TInlineAllocator<GhostsAtOnce>> Slots;
  TWeakObjectPtr<UMaterialInterface> Material;
  int32 Next = 0;
  bool bLooked = false;
};

struct FGhosts {
  TMap<FName, FGhostsOfLook> Looks;  // NAME_None: the shared hologram
};

// Fx.md 5.3: a look "<figure>:<pool>" is the material of Shaders/<Figure>/<Pool>.ush.
UMaterialInterface* MaterialOf(FGhostsOfLook& OfLook, FName Look) {
  if (!OfLook.bLooked) {
    OfLook.bLooked = true;
    FString Asset = TEXT("M_SharedGhost");
    if (!Look.IsNone()) {
      FString Figure, Pool;
      if (!Look.ToString().Split(TEXT(":"), &Figure, &Pool) || Figure.IsEmpty() || Pool.IsEmpty()) return nullptr;
      Figure[0] = FChar::ToUpper(Figure[0]);
      Pool[0] = FChar::ToUpper(Pool[0]);
      Asset = TEXT("M_") + Figure + Pool;
    }
    OfLook.Material = LoadObject<UMaterialInterface>(nullptr, *(TEXT("/Game/Fx/") + Asset + TEXT(".") + Asset), nullptr, LOAD_NoWarn);
    if (!OfLook.Material.IsValid()) UE_LOG(LogCyberlaneFx, Warning, TEXT("CYBERLANE fx: no afterimages of the look '%s': /Game/Fx/%s is missing"), *Look.ToString(), *Asset);
  }
  return OfLook.Material.Get();
}

// A piece of the ghost: the same mesh as a piece of the body, its bones written once from the body's pose.
void FreezePiece(FGhost& Ghost, int32 Index, ACyberlaneFxSparks& Owner, USkeletalMeshComponent& Source, int32 Lod, TConstArrayView<int32> Shown,
            UMaterialInstanceDynamic& Surface) {
  if (Index == Ghost.Pieces.Num()) Ghost.Pieces.AddDefaulted();
  UPoseableMeshComponent* Piece = Ghost.Pieces[Index].Get();
  if (!Piece) {
    Piece = NewObject<UPoseableMeshComponent>(&Owner, NAME_None, RF_Transient);
    Owner.AddInstanceComponent(Piece);
    Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Piece->SetGenerateOverlapEvents(false);
    Piece->SetCastShadow(false);
    Piece->SetTranslucentSortPriority(CyberlaneFxSortPriority(CyberlaneFxOrder::Ghosts));
    Piece->RegisterComponent();
    Ghost.Pieces[Index] = Piece;
  }
  USkeletalMesh* Mesh = Source.GetSkeletalMeshAsset();
  if (Piece->GetSkinnedAsset() != Mesh) Piece->SetSkinnedAssetAndUpdate(Mesh);
  const FTransform ComponentToWorld = Source.GetComponentTransform();
  Piece->SetWorldTransform(ComponentToWorld);

  // Every bone in world space first, then each against its parent: walking from the last bone down, a parent
  // (always of a lower index) is still in world space when its child is taken against it.
  const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
  TArray<FTransform>& Bones = Piece->BoneSpaceTransforms;
  for (int32 Bone = 0; Bone < Bones.Num(); ++Bone) Bones[Bone] = Source.GetBoneTransform(Bone);
  for (int32 Bone = Bones.Num() - 1; Bone >= 0; --Bone) {
    const int32 Parent = Skeleton.GetParentIndex(Bone);
    Bones[Bone] = Bones[Bone].GetRelativeTransform(Parent == INDEX_NONE ? ComponentToWorld : Bones[Parent]);
  }
  Piece->MarkRefreshTransformDirty();

  Piece->SetForcedLOD(Lod + 1);
  for (int32 Slot = 0; Slot < Piece->GetNumMaterials(); ++Slot) Piece->SetMaterial(Slot, &Surface);
  // Only what the body shows: no outline hull, nothing translucent.
  const TArray<FSkelMeshRenderSection>& Sections = Source.GetSkeletalMeshRenderData()->LODRenderData[Lod].RenderSections;
  for (int32 Section = 0; Section < Sections.Num(); ++Section) {
    const int32 Slot = Sections[Section].MaterialIndex;
    Piece->ShowMaterialSection(Slot, Section, Shown.Contains(Slot), Lod);
  }
  Piece->SetVisibility(true);
}
}  // namespace CyberlaneFxGhosts

void FCyberlaneFxRuntime::Ghost(cl::view::EntityId Unit, const FLinearColor& Team, const FLinearColor& Accent, float Life, float Hdr, FName Look) {
  using namespace CyberlaneFxGhosts;
  ACyberlaneFxSparks* Owner = SparkPool.Get();
  const UWorld* Mine = World();
  const UCyberlaneFiguresSubsystem* Figures = Mine ? Mine->GetSubsystem<UCyberlaneFiguresSubsystem>() : nullptr;
  if (!Owner || !Figures || Life <= 0.f) return;
  // A unit without a drawn figure gives no ghost.
  const USkeletalMeshComponent* Lead = Figures->BodyMesh(Unit);
  const AActor* Body = Lead ? Lead->GetOwner() : nullptr;
  if (!Body || Body->IsHidden()) return;

  FGhosts& Ghosts = Part<FGhosts>();
  FGhostsOfLook* OfLook = &Ghosts.Looks.FindOrAdd(Look);
  UMaterialInterface* Material = MaterialOf(*OfLook, Look);
  if (!Material && !Look.IsNone()) {
    // A kit's look that is not built: the shared hologram instead.
    OfLook = &Ghosts.Looks.FindOrAdd(NAME_None);
    Material = MaterialOf(*OfLook, NAME_None);
  }
  if (!Material) return;
  if (OfLook->Slots.IsEmpty()) OfLook->Slots.SetNum(OfLook == Ghosts.Looks.Find(NAME_None) ? GhostsAtOnce : GhostsAtOncePerLook);
  FGhost& Ghost = OfLook->Slots[OfLook->Next];

  static const FName TeamName(TEXT("Team")), AccentName(TEXT("Accent")), IntensityName(TEXT("Intensity")), AgeName(TEXT("T"));
  int32 Frozen = 0;
  TInlineComponentArray<USkeletalMeshComponent*> Pieces(Body);
  for (USkeletalMeshComponent* Source : Pieces) {
    if (!Source->IsRegistered() || !Source->IsVisible() || Source->bHiddenInGame || !Source->GetSkeletalMeshAsset()) continue;
    if (Source != Lead && Source->LeaderPoseComponent.Get() != Lead) continue;
    const FSkeletalMeshRenderData* Data = Source->GetSkeletalMeshRenderData();
    const int32 Lod = Source->GetPredictedLODLevel();
    if (!Data || !Data->LODRenderData.IsValidIndex(Lod)) continue;
    TArray<int32, TInlineAllocator<16>> Shown;
    for (const FSkelMeshRenderSection& Section : Data->LODRenderData[Lod].RenderSections) {
      const UMaterialInterface* Skin = Source->GetMaterial(Section.MaterialIndex);
      if (!Skin || Section.bDisabled || !Source->IsMaterialSectionShown(Section.MaterialIndex, Lod)) continue;
      if (Skin->GetBlendMode() == BLEND_Opaque || Skin->GetBlendMode() == BLEND_Masked) Shown.AddUnique(Section.MaterialIndex);
    }
    if (Shown.IsEmpty()) continue;
    if (Frozen == 0) {
      Ghost.Hide();
      UMaterialInstanceDynamic* Surface = Ghost.Surface.Get();
      if (!Surface || Surface->Parent != Material) {
        Surface = UMaterialInstanceDynamic::Create(Material, Owner);
        Ghost.Surface = Surface;
      }
      Ghost.Born = Clock();
      Ghost.Life = Life;
      // The budget does not touch ghosts: Intensity is the caller's strength as it is.
      Surface->SetVectorParameterValue(TeamName, Team);
      Surface->SetVectorParameterValue(AccentName, Accent);
      Surface->SetScalarParameterValue(IntensityName, Hdr);
      Surface->SetScalarParameterValue(AgeName, 0.f);
    }
    FreezePiece(Ghost, Frozen, *Owner, *Source, Lod, Shown, *Ghost.Surface.Get());
    ++Frozen;
  }
  if (Frozen > 0) OfLook->Next = (OfLook->Next + 1) % OfLook->Slots.Num();
}

void FCyberlaneFxRuntime::StepGhosts() {
  using namespace CyberlaneFxGhosts;
  FGhosts* Ghosts = FindPart<FGhosts>();
  if (!Ghosts) return;
  static const FName AgeName(TEXT("T"));
  const double Now = Clock();
  for (TPair<FName, FGhostsOfLook>& Pair : Ghosts->Looks) {
    for (FGhost& Ghost : Pair.Value.Slots) {
      if (Ghost.Life <= 0.f) continue;
      const double Age = (Now - Ghost.Born) / Ghost.Life;
      UMaterialInstanceDynamic* Surface = Ghost.Surface.Get();
      // Ended, or born on a clock that has since stepped back.
      if (Age >= 1.0 || Age < 0.0 || !Surface) {
        Ghost.Hide();
        continue;
      }
      Surface->SetScalarParameterValue(AgeName, static_cast<float>(Age));
    }
  }
}
