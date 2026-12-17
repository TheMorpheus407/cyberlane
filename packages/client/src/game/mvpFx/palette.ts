// MVP's colours (`docs/characters/mvp.md`: polished brass and navy, with ivory enamel). The team colour enters her
// effects only as the glow of the mainspring behind her chest window, so every shape is brass first.

/** Polished brass: the body of every gear, plate and hand. */
export const MVP_BRASS = 0xebc76a;
/** Ivory enamel: the hot line and the core of an impact; small on purpose. */
export const MVP_IVORY = 0xfff1d6;
/** The gold of the repaired crack across her cheek. */
export const MVP_KINTSUGI = 0xffd27a;

/** GLSL: brass in three flat tones, navy enamel, ivory. `acc` is `uAccent` (brass). */
export const MVP_PALETTE_GLSL = /* glsl */ `
  const vec3 MVP_NAVY = vec3(0.016, 0.034, 0.135);
  const vec3 MVP_IVORY = vec3(1.0, 0.92, 0.76);
  const float TAU = 6.2831853;

  vec3 brassTone(vec3 acc, float t) {
    // Below 0.08 the surface is navy enamel, lifted so that it holds against the dark road.
    if (t < 0.08) return vec3(0.035, 0.085, 0.36);
    vec3 deep = acc * vec3(0.34, 0.24, 0.16);
    vec3 pale = mix(acc, MVP_IVORY, 0.45) * 1.12;
    return t < 0.5 ? mix(deep, acc, smoothstep(0.18, 0.26, t)) : mix(acc, pale, smoothstep(0.70, 0.76, t));
  }

  // The mainspring's glow keeps the team's hue at full saturation so that it never reads as brass.
  vec3 springGlow(vec3 c) {
    float mn = min(c.r, min(c.g, c.b));
    float mx = max(c.r, max(c.g, c.b));
    vec3 pure = max(c - vec3(mn * 0.9), vec3(0.0));
    float pmx = max(pure.r, max(pure.g, pure.b));
    return pmx > 1e-4 ? pure * (mx / pmx) : c;
  }

  float aa(float d) { return 1.0 - smoothstep(0.0, max(fwidth(d) * 1.4, 0.003), d); }
  float hash1(float n) { return fract(sin(n * 127.1) * 43758.5453); }
`;
