// OMA's three drafting pools, from fx/oma.md, “Pools” and “OmaPools.cpp”.
// Browser references: omaFx/draft.ts (unit meshes and pool settings) and omaFx/shaders.ts
// (pixel masks, colour, age and figure windows in the three registered materials).
// OmaDraft sets instance dimensions, height and pitch. SharedPools owns the whack's arcLines.
#include "CyberlaneFxPoolRegistry.h"

namespace {
// Unit geometry in Unreal's ground plane. U increases to the right and V increases forward.
void BuildDraftQuad(FCyberlaneFxShape& Shape, float HalfWidth, float NearY, float FarY) {
  Shape.Positions = {FVector3f(-HalfWidth, NearY, 0.f), FVector3f(HalfWidth, NearY, 0.f), FVector3f(-HalfWidth, FarY, 0.f),
                     FVector3f(HalfWidth, FarY, 0.f)};
  Shape.UVs = {FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(0.f, 1.f), FVector2f(1.f, 1.f)};
  // Clockwise from above, matching the front face of the runtime's ground plane.
  Shape.Triangles = {0, 2, 1, 1, 2, 3};
}

void BuildOmaSheet(FCyberlaneFxShape& Shape) {
  BuildDraftQuad(Shape, 1.f, -1.f, 1.f);
}

void BuildOmaLine(FCyberlaneFxShape& Shape) {
  BuildDraftQuad(Shape, 0.5f, 0.f, 1.f);
}
}  // namespace

CYBERLANE_REGISTER(FxPool, OmaPools) {
  Registry.Add(TEXT("oma:sheets"), {14, 6.5f, false, TEXT("Oma/Sheets"), &BuildOmaSheet});
  Registry.Add(TEXT("oma:lines"), {24, 8.9f, false, TEXT("Oma/Lines"), &BuildOmaLine});
  Registry.Add(TEXT("oma:marks"), {20, 9.05f, false, TEXT("Oma/Marks"), &BuildOmaSheet});
}
