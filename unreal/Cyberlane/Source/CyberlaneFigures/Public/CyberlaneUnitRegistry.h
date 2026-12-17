// Unit model registry from Figures.md section 3, with subtype settings from section 6. Browser references: none.
#pragma once

#include "CoreMinimal.h"
#include "Containers/UnrealString.h"
#include "Math/Color.h"
#include "CyberlaneRegistry.h"

/** One unit model: a Drone, a neutral, a summon (Units/<Name>.cpp). Id is the entity subtype. */
struct FCyberlaneUnitEntry {
  /** Mesh of the delivered unit model. */
  FString Mesh;

  /** Unitless model scale for this subtype. */
  float Scale;

  /** Height of the model above the ground, in metres. */
  float Lift;

  /** Linear LED colour when the unit is neutral. */
  FLinearColor NeutralLed;
};

/** Unit models keyed by entity subtype. */
using FCyberlaneUnitRegistry = TCyberlaneRegistry<FCyberlaneUnitEntry>;

/** Accessor for the unit model registry. */
CYBERLANE_DECLARE_REGISTRY(CYBERLANEFIGURES_API, Unit)
