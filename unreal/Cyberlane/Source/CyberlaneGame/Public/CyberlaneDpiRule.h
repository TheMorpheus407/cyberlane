#pragma once
#include "CoreMinimal.h"
#include "Engine/DPICustomScalingRule.h"
#include "CyberlaneDpiRule.generated.h"

/**
 * How large one Slate unit is on the screen (Config/DefaultEngine.ini, UserInterfaceSettings). The interface's
 * sheets take one Slate unit for one CSS pixel of the browser client, and a browser lays a page out in the system's
 * scaled pixels: so the scale is the system's scale factor of the window's monitor (the browser's devicePixelRatio),
 * 1 where the system does not scale. The engine's default curve scaled by the window's shortest side instead
 * (1.33 at 3440 x 1440, 2.37 at 3840 x 2560).
 * `-CyberlaneUiScale=<factor>` on the command line overrides what the system reports (a launcher line, a picture).
 * This is the interface's one scale: the engine divides the window's own DPI factor (2 under Xwayland with
 * Xft.dpi 192, from SDL) out again (SGameLayerManager::GetGameViewportDPIScale), so Slate draws and hit-tests at
 * exactly this value. Measured: 1920 x 1280 units at 2 device pixels per unit on
 * a 3840 x 2560 screen with the desktop scaled by 2; only the very first frame lays out at 4, before the viewport's geometry
 * carries the window's DPI.
 */
UCLASS()
class CYBERLANEGAME_API UCyberlaneDpiRule : public UDPICustomScalingRule {
  GENERATED_BODY()
public:
  virtual float GetDPIScaleBasedOnSize(FIntPoint Size) const override;
};
