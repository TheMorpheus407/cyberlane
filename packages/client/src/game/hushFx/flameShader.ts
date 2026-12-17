// One candle flame of HUSH's emblem (a row of five). The team colour is its halo, as on the lens bar across his
// eyes; the flame itself is candle light with a bone-white heart. A flame can stand unlit as an outline, light at a
// set moment and go out at another, so a row can count in or go out one by one from five long-lived meshes.
import { HUSH_FRAG_HEAD } from "./shaderCommon.ts";

/**
 * `uParam.x` age 0..1, `uParam.y` one of `FLAME`, `uParam.z` intensity, `uParam.w` 1 = held (refreshed every
 * frame, lit by `uExtra.y` alone).
 * `uExtra.x` seed of its flicker, `uExtra.y` share of the life at which it lights (0 = lit from birth, above 1 =
 * never), `uExtra.z` share at which it goes out (0 = burns to the end).
 */
export const FLAME_FRAG = /* glsl */ `
  ${HUSH_FRAG_HEAD}

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float boxed = step(0.5, uParam.y);
    float hdr = uParam.z;
    float held = step(0.5, uParam.w);
    float seed = uExtra.x;
    vec3 team = electricTeam(uTeam);

    float litFrom = uExtra.y;
    float litTo = uExtra.z > 0.0 ? uExtra.z : 2.0;
    float lit = mix(smoothstep(litFrom, litFrom + 0.06, age) * (1.0 - smoothstep(litTo, litTo + 0.08, age)), 1.0 - step(1.0, litFrom), held);
    float present = mix(smoothstep(0.0, 0.05, age) * (1.0 - smoothstep(0.88, 1.0, age)), 1.0, held);

    // The flame fills the quad's height; it leans and breathes a little, more at the tip than at the foot.
    float scale = vHalf.y * mix(1.0, 0.72, boxed);
    vec2 q = vM / max(scale, 1e-4);
    float tip = smoothstep(-0.5, 0.7, q.y);
    q.x += sin(uTime * 7.0 + seed * 6.3) * 0.07 * tip;
    q.y -= sin(uTime * 11.0 + seed * 4.1) * 0.035 * tip;
    float grow = mix(0.55, 1.0, lit);
    float d = flameD(vec2(q.x, q.y * 0.72 - 0.02) / grow) * grow * scale;

    float body = fillD(d) * lit;
    float heart = fillD(flameD(vec2(q.x, q.y * 0.72 + 0.14) / (grow * 0.52)) * grow * 0.52 * scale) * lit;
    float outline = lineD(d, 0.012) * mix(0.55, 0.0, lit);
    // The halo ends inside the quad, or the quad's own outline would show as a square of light.
    float halo = exp(-max(d, 0.0) / (0.10 * scale + 0.01)) * (1.0 - fillD(d)) * lit * 0.4 * smoothstep(0.0, 0.3 * vHalf.x, -boxD(vM, vHalf));
    float frame = boxed * lineD(boxD(vM, vHalf * 0.94), 0.016);

    vec3 col = mix(team * 1.2, CANDLE * 1.7, body);
    col = mix(col, vec3(1.0, 0.93, 0.80) * 2.3, heart);
    col = mix(col, BONE * 1.1, max(outline, frame) * (1.0 - body));
    float alpha = max(max(body, halo), max(outline, frame * 0.9)) * present;
    if (alpha < 0.02) discard;

    alpha *= mix(0.3, 1.0, bodyWindow());
    gl_FragColor = vec4(col * hdr * alpha, alpha * mix(0.25, 1.0, max(body, max(outline, frame))));
    #include <colorspace_fragment>
  }
`;
