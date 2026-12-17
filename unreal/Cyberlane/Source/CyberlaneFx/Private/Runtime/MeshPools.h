// The instanced mesh pools of one effect runtime. docs/unreal/modules/Fx.md, sections 5.1 and 5.2;
// docs/unreal/modules/fx/shared.md, "MeshPools.{h,cpp}".
// Browser reference: sudoFx/meshEngine.ts:83-92, 183-325.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;

/** One instanced component per built pool of CyberlaneFxPoolRegistry(), as components of the runtime's spark actor. */
class FCyberlaneFxMeshPools {
public:
  /**
   * Builds every pool "shared:<pool>" and every pool "<figure>:<pool>" of a figure in Figures (the figure ids of
   * the match's players): its mesh from the entry's Shape, its material /Game/Fx/M_<Figure><Pool>, Count instances.
   * Runtime/BeatDispatch.cpp calls it when a match's players are known; a second call drops what was built and
   * builds again.
   */
  void Build(FCyberlaneFxRuntime& Runtime, TConstArrayView<FName> Figures);

  /**
   * Starts one instance, or refreshes the live instance of the same non-zero Tag: the same tag, else the first
   * slot that is not live, else the oldest. Its birth is Now + Mesh.Delay on the effect clock; until then it is
   * not drawn. Tag is what the pool stores for Mesh.Tag (FCyberlaneFxRuntime::KitTag). A pool that is not built
   * draws nothing and is logged once.
   */
  void Emit(double Now, const FCyberlaneFxMesh& Mesh, int32 Tag);

  /**
   * Steps every pool to Now: ends, moves and writes the per-instance data, with Budget for the intensity and the
   * ground fade, anchors read through Runtime.Socket, billboards turned to Runtime.View. Returns the live
   * instances of all pools.
   */
  int32 Step(double Now, float Budget, const FCyberlaneFxRuntime& Runtime);

  /**
   * Behind the loading card: every built pool that draws nothing puts one instance of a centimetre at the world point,
   * with every instance value 0 (no intensity), and is drawn, so that its pipelines exist and its textures are in
   * memory before the first effect of a match; `bOn` false takes the instances away again. Returns the pools built.
   */
  int32 Warm(bool bOn, const FVector& At);

  /** The live instances of all pools as of the last Step. */
  int32 Live() const { return LiveCount; }

  /** The material of a built pool (for a socket trail's strip); nullptr if no pool of that id is built. */
  UMaterialInterface* Material(FName Pool) const;

private:
  struct FInstance {
    FCyberlaneFxMesh Mesh;
    int32 Tag = 0;
    double Birth = 0.0;
    FVector Anchor = FVector::ZeroVector;  // the socket's last answer
    bool bInUse = false;
  };
  struct FPool {
    TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
    TWeakObjectPtr<UMaterialInterface> Material;
    TArray<FInstance> Slots;
    int32 Shown = 0;  // instances with a scale after the last Step
    bool bGroundFade = false;
  };
  /** One instance as it is drawn this frame; a pool's are sorted back to front. */
  struct FDrawn {
    int32 Slot = 0;
    float T = 0.f;
    double DistanceSquared = 0.0;
    FTransform Transform;
  };

  void Drop();
  void ReportMissing(FName Pool);

  TMap<FName, FPool> Pools;
  TSet<FName> Missing;
  TWeakObjectPtr<UMaterialParameterCollection> Collection;
  // Scratch of Step, kept so that a frame allocates nothing.
  TArray<FDrawn> Drawn;
  TArray<FTransform> Transforms;
  TArray<float> Floats;
  int32 LiveCount = 0;
};

/** The pools of a runtime: made on the first call, destroyed with the runtime. */
inline FCyberlaneFxMeshPools& CyberlaneFxMeshPools(FCyberlaneFxRuntime& Runtime) {
  return Runtime.Part<FCyberlaneFxMeshPools>();
}
