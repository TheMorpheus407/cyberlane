#pragma once
#include "CoreMinimal.h"
#include "CyberlaneRegistry.h"

/** The ultimate's banner of a figure (drawn by the interface; docs/unreal/modules/fx/<figure>.md has the values). */
struct FCyberlaneCutIn {
  FString Art;       // path below art/
  FString Tag;       // "SUDO // OVERRIDE"
  FLinearColor Accent = FLinearColor::White;
  FVector2D Focus = FVector2D(0.5, 0.4);
};

/** The effect kit of one figure (Kits/<Figure>/<Figure>Kit.cpp). Id is the figure id. */
struct FCyberlaneKitEntry {
  FLinearColor Accent = FLinearColor::White;
  /** The socket the basic attack's charge sits on. */
  FName PrepSocket;
  /** Shared effects this kit draws itself: shotBolt, handTrails, respawnColumn, basicImpact, telegraphFill. */
  TArray<FName> Replaces;
  FCyberlaneCutIn CutIn;
  /** Seconds between two motes of the Uplink channel at a progress and anticipation (each kit has its own pace). */
  TFunction<float(float Progress, float Anticipation)> MoteInterval;
};
using FCyberlaneKitRegistry = TCyberlaneRegistry<FCyberlaneKitEntry>;
CYBERLANE_DECLARE_REGISTRY(CYBERLANEFX_API, Kit)
