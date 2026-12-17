/** World layer registry from World.md sections 3 and 4. Browser file references: none. */
#pragma once
#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "CyberlaneRegistry.h"

class FJsonObject;
class UWorld;
class UCyberlaneWorldSubsystem;

namespace cl::view {
struct World;
struct Frame;
}  // namespace cl::view

/** What a layer builds from: the world to spawn into and the scene description (unreal/README.md). */
struct FCyberlaneWorldBuild {
  /** Unreal world in which the layer spawns its actors. */
  UWorld* World = nullptr;
  /** Laid-out world supplied by the frame that triggered the build. */
  const cl::view::World* Layout = nullptr;
  /** Scene description supplied by LoadScene for the proof path. */
  const FJsonObject* Scene = nullptr;
  /** World subsystem through which layers share state. */
  UCyberlaneWorldSubsystem* Subsystem = nullptr;
};

/** One layer of the built world: ground, walls, buildings, lamps, the night (Layers/<Name>.cpp). Layers build in ascending Order. */
struct FCyberlaneWorldLayerEntry {
  /** Unitless build priority. Layers build in ascending order. */
  int32 Order = 0;
  /** Instantiates the layer from the supplied build context. */
  TFunction<void(const FCyberlaneWorldBuild&)> Build;
  /** Optional hook called each frame after any world rebuild. */
  TFunction<void(const cl::view::Frame&, UWorld*)> Frame;
};
/** Registry of self-registering world layers. */
using FCyberlaneWorldLayerRegistry = TCyberlaneRegistry<FCyberlaneWorldLayerEntry>;
/** Accessor for the world layer registry. */
CYBERLANE_DECLARE_REGISTRY(CYBERLANEWORLD_API, WorldLayer)
