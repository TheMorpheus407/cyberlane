// How the paving shaders read the planar mirror of the street (StreetOptics).
// Mirror alpha is the class of what was hit: below 0.08 open sky, 0.08 to 0.5 an unlit wall, roof or deck (it hides
// what is behind it), above 0.85 something that emits light.
export const MIRROR_GLSL = /* glsl */ `
  uniform sampler2D mirrorMap;
  uniform sampler2D mirrorRough;
  uniform mat4 mirrorView;
  uniform float hasMirror;

  #if defined(BUILD_LANE) || defined(BUILD_ALLEY)
  // Calm continuous wet film (Backstreet): soft four-tap blur, strict wall occlusion, restrained blend.
  vec3 streetMirror(vec3 ground, vec2 xz, vec2 bend, float puddle, float facet) {
    if (hasMirror < 0.5) return ground;
    vec4 clip = mirrorView * vec4(xz.x + bend.x * 0.22, 0.0, xz.y + bend.y * 0.22, 1.0);
    vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.002))) || any(greaterThan(uv, vec2(0.998)))) return ground;
    vec4 cExact = textureLod(mirrorMap, uv, 0.0);
    float isOcc = smoothstep(0.06, 0.14, cExact.a) * (1.0 - smoothstep(0.40, 0.54, cExact.a));
    if (isOcc > 0.5) return ground;
    vec2 blur = vec2(2.2 / 512.0, 2.8 / 288.0);
    vec4 t0 = textureLod(mirrorMap, clamp(uv - blur, vec2(0.002), vec2(0.998)), 0.9);
    vec4 t1 = textureLod(mirrorMap, clamp(uv + blur, vec2(0.002), vec2(0.998)), 0.9);
    vec4 t2 = textureLod(mirrorMap, clamp(uv + vec2(-blur.x, blur.y), vec2(0.002), vec2(0.998)), 0.9);
    vec4 t3 = textureLod(mirrorMap, clamp(uv + vec2(blur.x, -blur.y), vec2(0.002), vec2(0.998)), 0.9);
    float w0 = step(0.50, t0.a), w1 = step(0.50, t1.a), w2 = step(0.50, t2.a), w3 = step(0.50, t3.a);
    float wSum = (w0 + w1 + w2 + w3) * 0.25;
    if (wSum < 0.01) return ground;
    vec3 avg = (t0.rgb * w0 + t1.rgb * w1 + t2.rgb * w2 + t3.rgb * w3) / max(w0 + w1 + w2 + w3, 1.0);
    float pk = max(avg.r, max(avg.g, avg.b));
    vec3 calm = pk > 0.001 ? avg * (min(pk, 0.55) / (1.0 + pk * 0.65)) / pk * 0.72 : vec3(0.0);
    float mask = wSum * (0.04 + puddle * 0.16) * (0.48 + facet * 0.50);
    return mix(ground, calm * vec3(0.88, 0.92, 1.0), mask);
  }
  #else
  // The street's lights as the wet road returns them (the streaks of the rough pass), zero where nothing is lit.
  // The road shows no mirror image of fronts, lettering or bodies: a drawn shape upside down on the ground competes
  // with the figures standing on it.
  vec3 roadGlints(vec2 xz, vec2 bend) {
    if (hasMirror < 0.5) return vec3(0.0);
    vec4 clip = mirrorView * vec4(xz.x, 0.0, xz.y, 1.0);
    vec2 uv = clip.xy / clip.w * 0.5 + 0.5 + bend;
    if (any(lessThan(uv, vec2(0.002))) || any(greaterThan(uv, vec2(0.998)))) return vec3(0.0);
    return texture2D(mirrorRough, uv).rgb;
  }
  #endif
`;
