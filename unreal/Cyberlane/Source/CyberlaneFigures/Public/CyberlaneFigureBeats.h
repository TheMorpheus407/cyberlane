// Clip-frame beats for Fx and Audio. Design: docs/unreal/modules/Figures.md, section 3.
// Browser file references: none.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Array.h"
#include "Math/Vector.h"
#include "UObject/NameTypes.h"
#include "client/view/types.h"

/** Below this share of its integrity a structure shows its damaged state (structures_table.json: 50 %). Figures decides it; Fx reads it for the fracture. */
inline constexpr float kCyberlaneStructureDamagedBelow = 0.5f;

/** A beat raised when a figure's clip crosses a marker this frame. */
struct FCyberlaneFigureBeat {
  /** Team-scoped handle of the figure whose clip crossed the marker. */
  cl::view::EntityId Entity;

  /** Name of the marker crossed by the clip. */
  FName Marker;

  /** World location of the beat in Unreal centimetres. */
  FVector Location;

  /** World-space direction of the beat, unitless. */
  FVector Direction;

  /** Attack combo index, with zero selecting the base clip. */
  int32 Combo;

  /** Serial of the action that raised the beat, used to pair it with the view event. */
  uint32 ActionSerial;
};

/** Clip-frame beats reset each frame and read by Fx and Audio after ApplyFrame. */
using FCyberlaneFigureBeats = TArray<FCyberlaneFigureBeat>;
