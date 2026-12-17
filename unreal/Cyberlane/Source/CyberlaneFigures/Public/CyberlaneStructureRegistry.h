/** Structure model registry from docs/unreal/modules/Figures.md, section 3. Browser files: none. */
#pragma once
#include "CoreMinimal.h"
#include "CyberlaneRegistry.h"

/** One structure model: node, gate, core (Structures/<Name>.cpp). Id is the structure kind. */
struct FCyberlaneStructureEntry {
  /** Content path of the structure's imported skeletal mesh. */
  FString Mesh;
  /** Radius of the authored model in metres, used to scale it to the rules radius. */
  float AuthoredRadius;
  /** Maximum barrel pitch in degrees. */
  float PitchMaxDegrees;
  /** Height of the integrity bar above the structure's position in metres. */
  float BarLift;
};

/** Structure models keyed by structure kind. */
using FCyberlaneStructureRegistry = TCyberlaneRegistry<FCyberlaneStructureEntry>;

/** Accessor for the registered structure models. */
CYBERLANE_DECLARE_REGISTRY(CYBERLANEFIGURES_API, Structure)
