// The painted stroke every ribbon of SUDO's kit is drawn with (crescents, dome arcs, whips, coils, wakes).
// A stroke is paint in flat colour bands with a narrow hot line; nothing in it adds up to white, so
// overlapping strokes keep their colour and bloom only takes the hot line.
import { FIGURE_WINDOW_FRAG } from "./figureWindow.ts";
import { SUDO_PALETTE_GLSL } from "./shaders.ts";

/** Values of `uParam.w`. */
export const STROKE = {
  /** Opaque; wipes in from tail to tip and thins out to its outer line. */
  slash: 0,
  /** Translucent body between its lines, present at once. */
  ribbon: 1,
  /** Translucent and tail-heavy, present at once. */
  wake: 2,
  /** Translucent body between its lines; wipes in from tail to tip. */
  sweep: 3,
} as const;

/**
 * `uParam.x` age 0..1, `uParam.y` flow speed, `uParam.z` intensity, `uParam.w` one of `STROKE`.
 * `uExtra`: when `w` is set, the stroke ends toward the camera at world z = `y` + `z` (centre and reach), so a
 * dome over the lane does not draw across the roofs in front of it.
 * UV.x runs along the stroke from tail to tip, UV.y from the inner to the outer edge.
 */
export const STROKE_FRAG = /* glsl */ `
  uniform sampler2D uNoise;
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  uniform float uTime;
  varying vec2 vUv;
  varying vec3 vWorldPos;
  ${SUDO_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float speed = uParam.y;
    float hdr = uParam.z;
    float variant = uParam.w;
    float wipes = max(1.0 - step(0.5, variant), step(2.5, variant));
    float sheer = step(0.5, variant);
    float u = vUv.x;
    float v = vUv.y;

    // The flow texture carries streaks along its x axis; sampled long along the stroke they become bristle marks.
    vec3 nA = texture2D(uNoise, vec2(u * 1.3 - uTime * speed * 0.16, v * 0.62 + 0.13)).rgb;
    vec3 nB = texture2D(uNoise, vec2(u * 2.9 - uTime * speed * 0.31 + 0.37, v * 1.7 + 0.41)).rgb;
    float bristle = clamp(max(nA.r, nA.g) * 0.75 + max(nB.r, nB.g) * 0.55, 0.0, 1.0);
    float fine = clamp(nB.b * 0.6 + nA.b * 0.4, 0.0, 1.0);

    float wipe = mix(1.0, smoothstep(0.0, mix(0.14, 0.24, sheer), age), wipes);
    float lead = mix(1.0, smoothstep(wipe * 1.06, wipe * 1.06 - 0.05, u), wipes);
    float diss = smoothstep(0.42, 1.0, age);

    // Dissolve: the inner edge eats outward until only the outer line is left, the tail first.
    float inner = diss * (0.70 + 0.45 * (1.0 - u));
    float bodyEdge = v + (bristle - 0.3) * 0.34;
    float body = smoothstep(inner + 0.02, inner + 0.16, bodyEdge);
    float outerEdge = smoothstep(1.0, 0.955, v);
    float tail = smoothstep(0.02, 0.34, u + (bristle - 0.35) * 0.42 - diss * 0.25);
    float tip = smoothstep(1.0, 0.975, u);
    float shape = body * outerEdge * tail * tip * lead;
    float gone = 1.0 - smoothstep(0.86, 1.0, age);
    float kept = uExtra.w > 0.5 ? 1.0 - smoothstep(uExtra.z - 0.5, uExtra.z + 0.1, vWorldPos.z - uExtra.y) : 1.0;
    if (shape * gone * kept < 0.02) discard;

    vec3 team = electricTeam(uTeam);
    vec3 acc = fieryAccent(uAccent);
    vec3 deep = team * vec3(0.40, 0.26, 0.58);
    vec3 light = mix(team, vec3(1.0, 0.60, 0.80), 0.3) * 1.08;
    vec3 warm = acc * 1.25;
    vec3 hot = vec3(1.0, 0.93, 0.88) * 2.0;

    // Flat bands from the inner edge outward: shadow tone, team colour with a warm band, light, the hot line, team rim.
    float w = v + (bristle - 0.3) * 0.14;
    vec3 col = mix(deep, team, smoothstep(0.20, 0.26, w));
    float warmBand = smoothstep(0.30, 0.33, w) * smoothstep(0.54, 0.50, w);
    col = mix(col, warm, warmBand * (0.55 + 0.45 * smoothstep(0.10, 0.30, bristle + fine * 0.2)));
    // A sheer stroke keeps its body in the team colour; stacked sheer strokes with light bands turn pale.
    col = mix(col, light, smoothstep(0.66, 0.70, w) * smoothstep(0.92, 0.88, v) * (1.0 - 0.75 * sheer));
    float hotFrom = mix(0.79, 0.80, sheer);
    float hotLine = smoothstep(hotFrom, hotFrom + 0.03, w) * smoothstep(0.88, 0.85, v) * smoothstep(0.05, 0.30, u) * smoothstep(1.0, 0.82, u);
    col = mix(col, hot, hotLine);

    float fillAlpha = mix(0.92, variant > 1.5 && variant < 2.5 ? 0.18 : 0.26, sheer);
    float lineAlpha = max(hotLine, smoothstep(0.90, 0.94, v));
    float alpha = shape * gone * kept * max(fillAlpha * mix(0.55, 1.0, smoothstep(0.2, 0.5, w)), lineAlpha * 0.95);

    // On a figure or a team ring the fill of a stroke gives way and its lines thin, so body and ring read through.
    float open = figureWindow();
    alpha *= mix(mix(0.06, 0.24, lineAlpha), 1.0, open);
    col *= mix(0.72, 1.0, open);

    gl_FragColor = vec4(col * hdr * alpha, alpha);
    #include <colorspace_fragment>
  }
`;
