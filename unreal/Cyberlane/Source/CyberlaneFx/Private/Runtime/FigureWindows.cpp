// Where figures stand on the screen, for effects to thin out over them: the material parameter collection
// /Game/Fx/MPC_FxFigures, written every frame and read by the glue of every effect material.
// docs/unreal/modules/Fx.md 5.4; fx/shared.md, "FigureWindows.cpp".
// Browser reference: sudoFx/figureWindow.ts:6-93, game.ts:4210-4222.
#include "CyberlaneFxRuntime.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Runtime/FrameRead.h"
#include "Runtime/FxLog.h"
#include "SceneView.h"

namespace CyberlaneFxFigureWindows {
constexpr int32 MostFigures = 12;
// An Operative is drawn above this presence (Figures' bodies are shown from it on).
constexpr float DrawnAbovePresence = 0.3f;
constexpr double RingBeyondRadius = 0.25;
constexpr double FootHeight = 0.1, HeadHeight = 1.75;
constexpr double OffScreenBeyond = 1.3;
constexpr double LeastHalfAxis = 0.0001;

/** The collection and its parameters' names, found once per runtime. */
struct FCollection {
  TWeakObjectPtr<UMaterialParameterCollection> Asset;
  FName Count = TEXT("Count"), Aspect = TEXT("Aspect");
  FName Seg[MostFigures], Ring[MostFigures];
  bool bLooked = false;

  FCollection() {
    for (int32 Index = 0; Index < MostFigures; ++Index) {
      Seg[Index] = FName(*FString::Printf(TEXT("Seg%d"), Index));
      Ring[Index] = FName(*FString::Printf(TEXT("Ring%d"), Index));
    }
  }

  UMaterialParameterCollection* Find() {
    if (!bLooked) {
      bLooked = true;
      Asset = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Fx/MPC_FxFigures.MPC_FxFigures"), nullptr, LOAD_NoWarn);
      if (!Asset.IsValid()) UE_LOG(LogCyberlaneFx, Warning, TEXT("CYBERLANE fx: /Game/Fx/MPC_FxFigures is missing (Build/make_fx_materials.py makes it): effects do not thin out over figures"));
    }
    return Asset.Get();
  }
};
}  // namespace CyberlaneFxFigureWindows

void FCyberlaneFxRuntime::UpdateFigureWindows(const cl::view::Frame& Frame) {
  using namespace CyberlaneFxFigureWindows;
  UWorld* Mine = World();
  if (!Mine) return;
  FCollection& Collection = Part<FCollection>();
  UMaterialParameterCollection* Asset = Collection.Find();
  UMaterialParameterCollectionInstance* Instance = Asset ? Mine->GetParameterCollectionInstance(Asset) : nullptr;
  if (!Instance) return;

  int32 Count = 0;
  const APlayerController* Controller = Mine->GetFirstPlayerController();
  ULocalPlayer* Player = Controller ? Controller->GetLocalPlayer() : nullptr;
  FViewport* Viewport = Player && Player->ViewportClient ? Player->ViewportClient->Viewport : nullptr;
  FSceneViewProjectionData View;
  if (Viewport && Player->GetProjectionData(Viewport, View) && View.GetConstrainedViewRect().Area() > 0) {
    const FIntRect Rect = View.GetConstrainedViewRect();
    Instance->SetScalarParameterValue(Collection.Aspect, static_cast<float>(Rect.Width()) / Rect.Height());
    const FMatrix ViewProjection = View.ComputeViewProjectionMatrix();
    // A map point at a height on the screen, -1..1 with y up. The engine's depth is reversed: the far plane is at 0.
    const auto Project = [&ViewProjection](double X, double Y, double Height, FVector2D& Out, bool bMustBeInFront) {
      const FVector4 Clip = ViewProjection.TransformPosition(CyberlaneCoords::MapToWorld(X, Y, Height));
      if (Clip.W == 0.0 || (bMustBeInFront && (Clip.W < 0.0 || Clip.Z < 0.0))) return false;
      Out = FVector2D(Clip.X / Clip.W, Clip.Y / Clip.W);
      return true;
    };
    for (const cl::view::Entity& E : Frame.entities) {
      if (E.kind != cl::view::EntityKind::Operative || E.presence <= DrawnAbovePresence) continue;
      const double Ring = E.radius + RingBeyondRadius;
      FVector2D Foot, Head, Side, Front;
      if (!Project(E.pos.x, E.pos.y, FootHeight, Foot, true)) continue;
      if (FMath::Abs(Foot.X) > OffScreenBeyond || FMath::Abs(Foot.Y) > OffScreenBeyond) continue;
      if (!Project(E.pos.x, E.pos.y, HeadHeight, Head, false) || !Project(E.pos.x + Ring, E.pos.y, FootHeight, Side, false) ||
          !Project(E.pos.x, E.pos.y + Ring, FootHeight, Front, false))
        continue;
      Instance->SetVectorParameterValue(Collection.Seg[Count], FLinearColor(Foot.X, Foot.Y, Head.X, Head.Y));
      Instance->SetVectorParameterValue(Collection.Ring[Count], FLinearColor(Foot.X, Foot.Y, FMath::Max(LeastHalfAxis, FMath::Abs(Side.X - Foot.X)),
                                                                             FMath::Max(LeastHalfAxis, FMath::Abs(Front.Y - Foot.Y))));
      if (++Count == MostFigures) break;
    }
  }
  // Without a view no figure is written: every effect is drawn in full.
  Instance->SetScalarParameterValue(Collection.Count, static_cast<float>(Count));
}
