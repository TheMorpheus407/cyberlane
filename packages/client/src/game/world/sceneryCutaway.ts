/** The ring sits just above the road, while the tips of an animated shoe may pass below it. */
export const RING_ELEVATION = .03;

export const SCENERY_CUTAWAY = /* glsl */ `
  uniform sampler2D bodyDepth;
  uniform vec2 depthOrigin;
  uniform int bodyHoles;
  uniform bool maskReady;

  // Smooth wide-radius alpha fade for foreground roofs, walls, buildings, and kiosks (zero stipple noise).
  float sceneryCutawayAlpha(float depth, float worldHeight) {
    if (holesOn < .5 || holeCount == 0 || cameraPosition.y < 0. || worldHeight < 0.10) return 1.0;
    return holeAlpha(depth, 0, 0.04);
  }
`;
