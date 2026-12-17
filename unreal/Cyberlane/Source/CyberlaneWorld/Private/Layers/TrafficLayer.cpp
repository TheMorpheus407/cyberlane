// Traffic far below the deck and, on District, delivery drones over the central north alley: light streaks that run
// along their lanes (reference: world/atmosphere/distantTraffic.ts; World.md 5.6: secondary, free in its look).
// Instanced quads moved and drawn by M_Traffic (Build/make_street_life.py); the lanes come from the scene file's
// "streetLife.traffic" (Build/street_life.ts).
#include "CyberlaneCoords.h"
#include "CyberlaneJson.h"
#include "CyberlaneStreetAir.h"
#include "CyberlaneWorldLayerRegistry.h"
#include "CyberlaneWorldLog.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace CyberlaneJson;

CYBERLANE_REGISTER(WorldLayer, Traffic) {
  Registry.Add(TEXT("Traffic"), FCyberlaneWorldLayerEntry{62, [](const FCyberlaneWorldBuild& B) {
    if (!B.Scene) return;
    const TArray<TSharedPtr<FJsonValue>>* Streams;
    if (!Sub(*B.Scene, TEXT("streetLife")).TryGetArrayField(TEXT("traffic"), Streams)) return;
    ACyberlaneStreetAir* Traffic = B.World->SpawnActor<ACyberlaneStreetAir>();
    if (!Traffic->Setup(TEXT("M_Traffic"), 8, true)) return;
    for (const TSharedPtr<FJsonValue>& V : *Streams) {
      const FJsonObject& O = *V->AsObject();
      const FLinearColor C = Col(O, TEXT("color"), FLinearColor(1.f, 0.68f, 0.24f));
      const float Numbers[8] = {static_cast<float>(Num(O, TEXT("span"), 100)), static_cast<float>(Num(O, TEXT("speed"), 6)), static_cast<float>(Num(O, TEXT("dir"), 1)),
        static_cast<float>(Num(O, TEXT("length"), 2)), static_cast<float>(Num(O, TEXT("phase"), 0)), C.R, C.G, C.B};
      Traffic->Add(FTransform(CyberlaneCoords::MapToWorld(Num(O, TEXT("x0"), 0), Num(O, TEXT("y"), 0), Num(O, TEXT("height"), -4))), MakeArrayView(Numbers, 8));
    }
    Traffic->Look()->SetScalarParameterValue(TEXT("Strength"), Num(Sub(*B.Scene, TEXT("streetLifeLook")), TEXT("trafficStrength"), 3.0));
    UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE traffic: %d streaks"), Traffic->Commit());
  }});
}
