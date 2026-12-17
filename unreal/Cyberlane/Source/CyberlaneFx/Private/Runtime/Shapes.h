/**
 * Shared unit-shape builders from docs/unreal/modules/Fx.md §5 and the Shapes.{h,cpp}
 * section of docs/unreal/modules/fx/shared.md.
 * Browser reference: packages/client/src/game/sudoFx/geometries.ts.
 */
#pragma once

#include "CyberlaneFxPoolRegistry.h"

/** Unit shapes whose instance scale gives their size in the world. */
namespace CyberlaneFxShapes {
/** Upward-facing ground plane centred at the origin. Width and depth are in shape units. */
void Plane(FCyberlaneFxShape& Shape, float Width, float Depth);

/** Upright quad between the side and height limits in local shape units. */
void Quad(FCyberlaneFxShape& Shape, float MinSide, float MaxSide, float MinHeight, float MaxHeight);

/** Ground strip extending forward from the origin. Width and length are in shape units, with UV.x along its length. */
void Strip(FCyberlaneFxShape& Shape, float Width, float Length);

/** Flat ground band centred on forward. Arc is in radians, radii in shape units, and Segs counts divisions along the arc. */
void Annulus(FCyberlaneFxShape& Shape, float Arc, float InnerR, float OuterR, int32 Segs);

/** Rising ribbon around the vertical. Arc is in radians, radii in shape units, with Segs divisions along and Rings across. */
void Crescent(FCyberlaneFxShape& Shape, float Arc, float InnerR, float OuterR, int32 Segs, int32 Rings);

/** Open shell of unit base radius and height. Top is the upper radius in shape units, with segments around and up. */
void Cylinder(FCyberlaneFxShape& Shape, float Top, int32 RadialSegments, int32 HeightSegments);
}  // namespace CyberlaneFxShapes
