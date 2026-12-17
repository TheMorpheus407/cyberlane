export const CORE_CUTAWAY = /* glsl */ `
  #ifdef CORE_CUTAWAY
    uniform sampler2D bodyDepth;
    uniform sampler2D bodyColor;
    uniform vec2 depthOrigin;
    uniform vec2 depthSize;
    uniform float edgeWidth;
    uniform int bodyHoles;
    uniform bool maskReady;

    bool behindPlate(ivec2 at) {
      ivec2 size = ivec2(depthSize);
      if (any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, size))) return false;
      float z = texelFetch(bodyDepth, at, 0).r;
      return z < 1.0 && z > gl_FragCoord.z;
    }

    // Find the team accent colour of the nearest occluded Operative hole covering this screen pixel.
    vec4 nearestHoleColor(vec2 p, float depth) {
      vec4 bestCol = vec4(1.0, 0.25, 0.62, 0.0);
      float bestD = 1e9;
      for (int i = 0; i < 16; i++) {
        if (i >= holeCount) break;
        if ((bodyHoles & (1 << i)) == 0) continue;
        vec4 h = holes[i];
        if (depth >= h.w - 0.10) continue;
        float d = distance(p, h.xy) / max(h.z, 1.0);
        if (d < bestD) {
          bestD = d;
          bestCol = holeColors[i];
        }
      }
      return bestCol;
    }
  #endif

  // Clean, solid-preserving X-ray silhouette behind Core, Relay, Defense Nodes, Gates, and live Wrecker:
  // zero pixel discard, zero Bayer/IGN stippling, so the foreground structure stays 100% solid and depth
  // reads intuitively while any occluded Operative (local player, ally, or enemy) renders as a crisp
  // tinted silhouette with a clean team rim keyline.
  vec3 applyStructureXray(vec3 col, float depth) {
    if (cameraPosition.y < 0.0) return col;
    #ifdef CORE_CUTAWAY
      if (!maskReady || holesOn < 0.5) return col;
      vec2 p = gl_FragCoord.xy;
      vec2 local = p - depthOrigin;
      if (any(lessThan(local, vec2(0.0))) || any(greaterThanEqual(local, depthSize))) return col;
      ivec2 at = ivec2(floor(local));
      bool inside = behindPlate(at);
      float reachF = max(edgeWidth, 1.5);
      int reach = int(ceil(reachF));
      if (inside) {
        vec4 actorTex = texelFetch(bodyColor, at, 0);
        vec4 teamInfo = nearestHoleColor(p, depth);
        vec3 teamCol = teamInfo.rgb;
        // Detect inner contour rim where this silhouette pixel borders non-occluded armor.
        float distOut = reachF + 1.0;
        for (int y = -2; y <= 2; y++) {
          for (int x = -2; x <= 2; x++) {
            if (x == 0 && y == 0) continue;
            float d = length(vec2(x, y));
            if (d < distOut && !behindPlate(at + ivec2(x, y))) distOut = d;
          }
        }
        float innerRim = clamp((reachF + 0.5 - distOut) / max(reachF, 1.0), 0.0, 1.0);
        // Keep 34% of the darkened foreground armor/roof visible through the silhouette so 3D depth stays unmistakable!
        vec3 mutedArmor = col * 0.34 + vec3(0.014, 0.020, 0.036);
        vec3 tintedBody = mix(actorTex.rgb * 0.72, teamCol * 0.68, 0.44);
        vec3 fill = mix(mutedArmor, tintedBody, 0.66);
        vec3 rimCol = mix(teamCol, vec3(1.0, 0.96, 1.0), teamInfo.w > 0.5 ? 0.62 : 0.36);
        return mix(fill, rimCol, innerRim * 0.94);
      } else {
        // Crisp 2 px outer dark-ink halo separating the X-ray rim cleanly from bright white/magenta Core armor & dark roofs.
        float nearest = reachF + 1.0;
        for (int y = -2; y <= 2; y++) {
          for (int x = -2; x <= 2; x++) {
            if (x == 0 && y == 0) continue;
            if (abs(x) > reach || abs(y) > reach) continue;
            float d = length(vec2(x, y));
            if (d < nearest && behindPlate(at + ivec2(x, y))) nearest = d;
          }
        }
        float outerHalo = clamp(1.0 - (nearest - 0.85) / max(reachF * 0.85, 1.0), 0.0, 1.0);
        return mix(col, vec3(0.018, 0.024, 0.044), outerHalo * 0.86);
      }
    #else
      return col;
    #endif
  }

  // Compatibility helpers for first-frame field structure enamel shaders.
  vec2 structureCutaway(float depth) { return vec2(depth, 0.0); }
  vec3 cutawayPlate(vec3 col, float depth) { return applyStructureXray(col, depth); }
  vec3 cutawayEdge(vec3 col, float _edge) { return col; }
`;
