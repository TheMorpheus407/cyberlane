// GLSL ribbon & chain-arc shaders for FigureFxRenderer's single pooled draw call.
export const RIBBON_VERT = /* glsl */ `
  attribute vec3 aColor;
  attribute vec3 aAccent;
  attribute vec4 aInfo; // uAlong, vSide (-1..1), ageNorm (0..1), style (0..5)
  varying vec3 vColor;
  varying vec3 vAccent;
  varying vec4 vInfo;
  void main() {
    vColor = aColor;
    vAccent = aAccent;
    vInfo = aInfo;
    gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
  }
`;

export const RIBBON_FRAG = /* glsl */ `
  varying vec3 vColor;
  varying vec3 vAccent;
  varying vec4 vInfo;
  void main() {
    float u = vInfo.x;
    float v = abs(vInfo.y);
    float age = vInfo.z;
    int st = int(vInfo.w + 0.5);

    // Taper smoothly from bright leading strike tip (u=1) down to fine tail (u=0).
    float headFade = smoothstep(0.0, 0.14, 1.0 - u);
    float tailFade = smoothstep(0.0, 0.72, u);
    float env = mix(0.25, 1.0, u * u) * (1.0 - age * age);
    float halfW = mix(0.18, 1.0, pow(u, 0.65)) * (1.0 - age * 0.42);
    float pattern = 1.0;
    float snapStar = 0.0;

    if (st == 0) {
      // Sleek tapered anime neon whip calligraphy stroke (SUDO):
      // Soft feathered crescent tapering cleanly to fine tips, bright glowing spine, never a solid opaque plank.
      tailFade = smoothstep(0.0, 0.34, u);
      headFade = smoothstep(0.0, 0.18, 1.0 - u);
      float fadeAge = pow(max(1.0 - age, 0.0), 1.45);
      env = mix(0.28, 0.86, pow(u, 0.8)) * fadeAge;
      float belly = sin(clamp(u, 0.0, 1.0) * 3.14159);
      halfW = clamp(0.14 + 0.82 * pow(belly, 0.65) * mix(0.50, 1.0, u), 0.10, 0.96) * (1.0 - age * 0.36);
      float curveOff = 0.10 * (1.0 - u) * sin(u * 3.14159);
      v = abs(vInfo.y - curveOff);
      float speedLine = smoothstep(0.25, 0.90, abs(sin((v * 4.5 - u * 4.0 + age * 6.5) * 3.14159)));
      pattern = mix(0.82, 1.08, speedLine);
      float tipDist = length(vec2((u - 0.88) * 5.8, vInfo.y * 1.55));
      snapStar = smoothstep(0.75, 0.0, tipDist) * (1.0 - smoothstep(0.08, 0.45, age));
    } else if (st == 1) {
      // Heavy stepped slab blocks (HUSH)
      halfW = mix(0.55, 1.0, u) * (1.0 - age * 0.35);
      pattern = mix(0.65, 1.0, step(0.18, fract(u * 5.0)));
    } else if (st == 2) {
      halfW *= (0.3 + 0.7 * sin(3.14159 * u)) * (1.0 - 0.6*age);
      pattern = 0.78 + 0.22*u;
    } else if (st == 3) {
      // Crisp dotted drafting/laser ticks (AFK, OMA)
      pattern = mix(0.30, 1.0, step(0.24, fract(u * 12.0 - age * 1.5)));
    } else if (st == 4) {
      // Harmonic wave / clockwork ticks (HALO, MVP)
      float wave = 0.22 * sin(u * 18.85 - age * 6.0);
      v = abs(vInfo.y - wave * 0.45);
    } else if (st == 5) {
      // Saw blade (MAGPIE): one straight edge, the other cut into teeth that lean into the sweep.
      halfW *= (0.45 + 0.55 * sin(3.14159 * u)) * (1.0 - 0.5 * age);
      float tooth = fract(u * 10.0);
      float bite = tooth < 0.78 ? tooth / 0.78 : (1.0 - tooth) / 0.22;
      if (vInfo.y > 0.0) halfW *= mix(0.42, 1.0, bite);
      pattern = 0.86 + 0.14 * u;
    }

    float edge = halfW - v;
    float aa = max(fwidth(edge) * 1.4, 0.04);
    float mask = smoothstep(-aa, aa, edge) * pattern * tailFade * max(headFade, 0.65);
    if (mask * env + snapStar * 0.5 < 0.02) discard;

    // Crisp dark anime ink rim + strong team colour body + white-hot whip spine + warm character accent + snap flash!
    float rim = smoothstep(0.0, 0.26, edge);
    float spine = smoothstep(halfW * 0.44, 0.0, v);
    vec3 col = mix(vec3(0.09, 0.07, 0.14), vColor, rim);
    col = mix(col, vAccent, (1.0 - spine) * (st == 0 ? 0.62 : 0.42) * rim);
    col = mix(col, vec3(1.0), clamp(spine * 0.85 * smoothstep(0.18, 0.85, u) + snapStar * 0.95, 0.0, 1.0));
    if (st == 0) col *= 1.38 + (spine * 0.95 + snapStar * 1.25) * rim;
    gl_FragColor = vec4(col, clamp(mask * env * 1.18 + snapStar * 0.85, 0.0, 0.98));
    #include <colorspace_fragment>
  }
`;
