// The scanning glow before every freestanding sign: lines that climb its face and a slow pulse (reference:
// world/atmosphere/holoAuras.ts; World.md 5.1: signs hum, they never flicker). One card per sign, drawn by
// M_SignAura (Build/make_street_life.py); the signs come from the scene file's "streetLife.auras".
#include "CyberlaneCoords.h"
#include "CyberlaneJson.h"
#include "CyberlaneStreetAir.h"
#include "CyberlaneWorldLayerRegistry.h"
#include "CyberlaneWorldLog.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace CyberlaneJson;

CYBERLANE_REGISTER(WorldLayer, SignAuras) {
  Registry.Add(TEXT("SignAuras"), FCyberlaneWorldLayerEntry{64, [](const FCyberlaneWorldBuild& B) {
    if (!B.Scene) return;
    const TArray<TSharedPtr<FJsonValue>>* Signs;
    if (!Sub(*B.Scene, TEXT("streetLife")).TryGetArrayField(TEXT("auras"), Signs)) return;
    ACyberlaneStreetAir* Auras = B.World->SpawnActor<ACyberlaneStreetAir>();
    if (!Auras->Setup(TEXT("M_SignAura"), 7, true)) return;
    for (const TSharedPtr<FJsonValue>& V : *Signs) {
      const FJsonObject& O = *V->AsObject();
      const FLinearColor C = Col(O, TEXT("color"), FLinearColor(0.18f, 0.78f, 1.f));
      const float Numbers[7] = {static_cast<float>(Num(O, TEXT("width"), 2.5)), static_cast<float>(Num(O, TEXT("tall"), 1.3)), static_cast<float>(Num(O, TEXT("yaw"), 0)),
        static_cast<float>(Num(O, TEXT("seed"), 0)), C.R, C.G, C.B};
      Auras->Add(FTransform(CyberlaneCoords::MapToWorld(Num(O, TEXT("x"), 0), Num(O, TEXT("y"), 0), Num(O, TEXT("height"), 2.5))), MakeArrayView(Numbers, 7));
    }
    Auras->Look()->SetScalarParameterValue(TEXT("Strength"), Num(Sub(*B.Scene, TEXT("streetLifeLook")), TEXT("auraStrength"), 1.0));
    UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE sign auras: %d"), Auras->Commit());
  }});
}
