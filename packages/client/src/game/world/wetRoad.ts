import { POOL_LEVEL, RUNOFF_GLSL, WET_DEPTH } from "./wetness.ts";

/**
 * Ceilings for what the road may show (the strongest colour channel, linear light before the grade): for the
 * street's lights where units stand (the crown of the road) and along the curbs, and for the finished surface
 * anywhere. The rule, set against the key image: calmer and less glossy than painted, the scene stays easy
 * to read. So the lights are short and broken, strongest at the curb they come from, and faint on the crown; under
 * and around every body they are quietened further (groundPresence).
 */
export const ROAD_BUDGET = { playPeak: 0.19, curbPeak: 0.6, ceiling: 0.6 } as const;

/**
 * District's road on the high and medium tiers: deep blue-black asphalt with a fine grain, the street's lights on it
 * as short streaks broken into dashes by the grain and the ruts (fixed to the ground: nothing crawls), soft darker
 * pools where the wetness map holds water (there the lights lie smoother), rain rings everywhere it is wet. Needs
 * MIRROR_GLSL, GROUND_PRESENCE_GLSL, the combat ground light and the structure spill in scope.
 */
export const DISTRICT_ROAD = /* glsl */ `
  uniform sampler2D wetMap;
  ${RUNOFF_GLSL}

  float roadHash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
  }
  // Gradient noise in 0..1: no lattice shows where it is thresholded, unlike value noise.
  float roadNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float a = 6.2831853 * roadHash(i), b = 6.2831853 * roadHash(i + vec2(1.0, 0.0));
    float c = 6.2831853 * roadHash(i + vec2(0.0, 1.0)), d = 6.2831853 * roadHash(i + vec2(1.0));
    float na = dot(vec2(cos(a), sin(a)), f), nb = dot(vec2(cos(b), sin(b)), f - vec2(1.0, 0.0));
    float nc = dot(vec2(cos(c), sin(c)), f - vec2(0.0, 1.0)), nd = dot(vec2(cos(d), sin(d)), f - vec2(1.0));
    return 0.5 + 0.7 * mix(mix(na, nb, u.x), mix(nc, nd, u.x), u.y);
  }

  // Rings of raindrops on the wet road, two sizes. xy bends what the water shows, z is the lit crest of a ring.
  vec3 rainRings(vec2 xz, float t) {
    vec2 grad = vec2(0.0);
    float crest = 0.0;
    for (int oct = 0; oct < 2; oct++) {
      float scale = oct == 0 ? 1.25 : 2.5;
      vec2 p = xz * scale + (oct == 0 ? vec2(0.0) : vec2(17.3, 9.1));
      vec2 cell = floor(p);
      vec2 f = fract(p);
      float h1 = roadHash(cell + 0.37);
      float h2 = roadHash(cell + 7.91);
      if (h1 < (oct == 0 ? 0.72 : 0.6)) continue;
      vec2 centre = vec2(0.5 + 0.12 * (h1 - 0.5), 0.5 + 0.12 * (h2 - 0.5));
      float phase = fract(t * (0.62 + 0.3 * h2) + h2 * 6.283);
      vec2 delta = f - centre;
      float dist = length(delta);
      float ringAt = dist - phase * 0.4;
      float life = (1.0 - phase) * (1.0 - phase) * smoothstep(0.0, 0.08, phase);
      vec2 dir = dist > 0.002 ? delta / dist : vec2(0.0);
      grad += dir * sin(ringAt * 46.0) * exp(-ringAt * ringAt * 300.0) * life;
      crest += exp(-ringAt * ringAt * 420.0) * life;
    }
    return vec3(grad, crest);
  }

  // Compresses a colour so that its strongest channel stays below the ceiling; the hue is kept.
  vec3 roadCeiling(vec3 c, float ceiling) {
    float peak = max(c.r, max(c.g, c.b));
    return c * (ceiling * (1.0 - exp(-peak / ceiling)) / max(peak, 1e-4));
  }

  vec3 districtRoad(vec3 lit, vec2 xz) {
    // Four taps half a texel apart: a single bilinear tap leaves the map's cells as kinks in a pool's outline.
    vec2 wetUv = xz / mapSize;
    vec2 wetStep = vec2(0.125) / mapSize;
    vec4 wet = (texture2D(wetMap, wetUv + wetStep) + texture2D(wetMap, wetUv - wetStep)
      + texture2D(wetMap, wetUv + vec2(wetStep.x, -wetStep.y)) + texture2D(wetMap, wetUv + vec2(-wetStep.x, wetStep.y))) * 0.25;
    float depth = wet.b * ${WET_DEPTH.toFixed(1)};
    // 0 in the gutters, 1 on the crown of the road where units stand.
    float play = smoothstep(1.2, 4.2, depth);

    float fine = roadNoise(mat2(0.8, 0.6, -0.6, 0.8) * xz * 11.0);
    float mid = roadNoise(mat2(0.6, -0.8, 0.8, 0.6) * xz * 4.7 + 3.1);
    float coarse = roadNoise(mat2(0.96, 0.28, -0.28, 0.96) * xz * 1.1 + 9.7);
    float aggregate = clamp(fine * 0.58 + mid * 0.42, 0.0, 1.0);

    // Standing water has no drawn outline: it comes in over a hand's width of ever wetter asphalt.
    float level = wet.r + wetRunoff(depth) + (coarse - 0.5) * 0.07;
    float pool = smoothstep(${(POOL_LEVEL - 0.035).toFixed(3)}, ${(POOL_LEVEL + 0.045).toFixed(3)}, level);
    float soak = smoothstep(${(POOL_LEVEL - 0.14).toFixed(2)}, ${POOL_LEVEL.toFixed(2)}, level);
    float damp = clamp(wet.g + soak * 0.3, 0.0, 1.0);
    // On damp asphalt the film lies in the pits between the stones: what it returns follows the grain.
    float glint = smoothstep(0.26, 0.78, aggregate);

    vec2 calmAt = groundPresence(xz);
    float calm = calmAt.x;
    float contact = calmAt.y;

    vec3 rings = rainRings(xz, uTime) * (0.35 + 0.65 * pool) * damp * (1.0 - calm * 0.8);
    vec2 bend = rings.xy * 0.006 + (vec2(fine, mid) - 0.5) * 0.0022 * (1.0 - pool);
    vec3 streaks = roadGlints(xz, bend);

    // A highlight is a continuous sheen that follows the asphalt's roughness: stronger where the film lies in the
    // pits between the stones, never cut off. It has no outline of its own and nothing in it can twinkle while the
    // camera travels.
    float sheen = mix(0.62, 1.12, smoothstep(0.2, 0.8, aggregate)) * mix(0.8, 1.1, smoothstep(0.3, 0.7, coarse));
    // The baked spill map is coarse: four taps keep its texels from showing as steps along the curb.
    vec2 lampUv = xz / mapSize;
    vec2 lampStep = vec2(0.35) / mapSize;
    vec3 lamps = (texture2D(reflections, lampUv + lampStep).rgb + texture2D(reflections, lampUv - lampStep).rgb
      + texture2D(reflections, lampUv + vec2(lampStep.x, -lampStep.y)).rgb + texture2D(reflections, lampUv + vec2(-lampStep.x, lampStep.y)).rgb) * 0.25;
    // A highlight lies only at the foot of a light: where the bake (which knows every wall, curb and pit of the
    // map) has light on the ground here or within two metres up the screen, where a highlight's own light stands.
    // The mirror the streaks come from sees only what is in the frame and would carry them across a yard.
    vec3 footA = texture2D(reflections, (xz - vec2(0.0, 1.1)) / mapSize).rgb;
    vec3 footB = texture2D(reflections, (xz - vec2(0.0, 2.2)) / mapSize).rgb;
    float here = max(lamps.r, max(lamps.g, lamps.b));
    float foot = max(max(footA.r, max(footA.g, footA.b)) * 0.8, max(footB.r, max(footB.g, footB.b)) * 0.55);
    float reached = smoothstep(0.003, 0.05, max(here, foot));
    vec3 reflected = streaks * mix(damp * sheen, 1.0, pool * 0.6) * reached;
    // A lamp's own colour, not its grey: the hue is deepened before the ceiling compresses the peak.
    float grey = dot(reflected, vec3(0.2126, 0.7152, 0.0722));
    reflected = max(mix(vec3(grey), reflected, 1.45), vec3(0.0)) * 1.2;
    reflected = roadCeiling(reflected, mix(${ROAD_BUDGET.curbPeak.toFixed(3)}, ${ROAD_BUDGET.playPeak.toFixed(3)}, play));
    reflected *= 1.0 - calm * 0.94;

    // The pool of light a lamp or a window lays on the ground beside it: on the curb side of the road only.
    vec3 spill = pow(max(lamps, vec3(0.0)), vec3(2.0)) * (0.2 + 0.24 * glint) * mix(1.25, 0.2, play) * (1.0 - calm * 0.8);

    // Wet asphalt is darker than dry and standing water darker still; what lifts it is the blue hour overhead, as a
    // cool near-black that never turns to milk.
    vec3 asphalt = lit * vec3(0.135, 0.165, 0.25) * (0.66 + 0.64 * aggregate) * mix(1.0, 0.66, damp) * mix(1.0, 0.5, pool);
    vec3 sky = vec3(0.009, 0.022, 0.066) * (damp * (0.25 + 0.55 * glint) * (1.0 - pool) + 0.34 * pool);

    vec3 col = (asphalt + sky) * (1.0 - contact * 0.42) + spill + reflected;
    col += (reflected * 1.6 + vec3(0.05, 0.11, 0.21)) * rings.z * 0.4;
    col += signalSpill(xz, bend, pool, glint) * 0.5 * (1.0 - calm * 0.3);
    col = roadCeiling(col, ${ROAD_BUDGET.ceiling.toFixed(2)});
    // Ability lights are the fight itself: they may outshine the road.
    return col + combatGroundLight(xz, bend * 20.0, pool, glint) + fxGroundSpill(xz, vec2(0.0), pool, glint);
  }
`;
