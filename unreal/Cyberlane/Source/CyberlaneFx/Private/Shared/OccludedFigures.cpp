// An Operative behind a structure, a building or a large unit stays readable: the thing in front shows the hidden
// part of the body as a tinted silhouette with a team-coloured rim and a dark outline.
// docs/unreal/modules/fx/shared.md, "OccludedFigures.cpp"; Fx.md 7.1 (`shared.occludedFigures`, once per frame).
// Browser reference: vfxCoreOcclusion.ts:18-79, vfxCoreShader.ts:11-89, vfxCoreWindow.ts:8-22, game.ts:3719-3835.
//
// This file registers the id and draws nothing. The effect cannot be built from this module with what exists:
// - It needs, per pixel of the surface in front, whether a body lies behind it and how far. A hidden body has left
//   nothing in the frame's own depth, so its depth must come from a second drawing of the bodies. The bodies are
//   Figures'; what Figures offers of them is the leading mesh of each (BodyMesh), for reading its pose.
// - The engine's two ways to that second drawing are the custom depth pass and a scene capture. Skinned meshes in
//   the custom depth pass lost the GPU on the build machine in tests, and every body here is
//   skinned. A scene capture of the bodies is untried there.
// - Either way the look itself (fill, rim and outline by the distance to the silhouette's edge in pixels) is a
//   post-process material over the whole picture. No build script makes one: Build/make_fx_materials.py builds the
//   pools' materials and nothing of that domain.
// What it takes: the pieces of a drawn body from Figures (every skinned component, to draw them once more into a
// depth picture), a post-process material from the build, and a measurement of that second drawing on the second
// machine. Figures' own outline of the covered own figure (Figures.md, `Look/SelfOutline.cpp`) needs the same three.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"

namespace CyberlaneFxOccludedFigures {
void SharedOccludedFigures(FCyberlaneFxRuntime&, const FCyberlaneFxBeat&) {}
}  // namespace CyberlaneFxOccludedFigures

CYBERLANE_REGISTER(Ability, SharedOccludedFigures) {
  using namespace CyberlaneFxOccludedFigures;
  Registry.Add(TEXT("shared.occludedFigures"), FCyberlaneAbilityEntry{TEXT("shared"), &SharedOccludedFigures});
}
