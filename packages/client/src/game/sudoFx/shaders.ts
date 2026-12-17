// Scene-referred linear HDR GLSL shaders for SUDO's 3D sculpted anime VFX meshes.
// Authored for Premultiplied Alpha (One, OneMinusSrcAlpha) so outer electric-magenta plasma halos stay pure
// luminous light (never occluding figures, bars, or team rings), crisp graphic ribbon bodies hold bold dark-magenta
// contrast even without bloom (?quality=low), and razor-thin white-hot spines feed tight Kawase bloom without whiteout!

import { FIGURE_WINDOW_FRAG, FIGURE_WINDOW_VERT_DECL, FIGURE_WINDOW_VERT_MAIN } from "./figureWindow.ts";

export const SUDO_MESH_VERT = /* glsl */ `
  ${FIGURE_WINDOW_VERT_DECL}
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vWorldPos;
  void main() {
    vUv = uv;
    vec4 wp = modelMatrix * vec4(position, 1.0);
    vWorldPos = wp.xyz;
    vNormalW = normalize(mat3(modelMatrix) * normal);
    gl_Position = projectionMatrix * viewMatrix * wp;
    ${FIGURE_WINDOW_VERT_MAIN}
  }
`;

export const SUDO_PALETTE_GLSL = /* glsl */ `
  // Purify linear team RGB so Team A (0xff4f9a) renders as electric hot fuchsia-magenta and Team B (0xd8f53a)
  // renders as electric neon lime — eliminating pastel salmon washout under filmic tone mapping!
  vec3 electricTeam(vec3 c) {
    float mx = max(c.r, max(c.g, c.b));
    float mn = min(c.r, min(c.g, c.b));
    vec3 pure = max(c - vec3(mn * 0.92), vec3(0.0));
    float pmx = max(pure.r, max(pure.g, pure.b));
    vec3 res = pmx > 1e-4 ? pure * (mx / pmx) : c;
    if (res.r > res.g * 2.0 && res.b > res.g * 1.5) {
      res.b = min(1.0, res.b * 1.38);
    }
    return res;
  }

  // Fiery warm apricot-gold linear accent (low blue so inner slash bands burn hot gold-orange instead of milky peach!)
  vec3 fieryAccent(vec3 a) {
    float mx = max(a.r, max(a.g, a.b));
    float mn = min(a.r, min(a.g, a.b));
    vec3 pure = max(a - vec3(mn * 0.86), vec3(0.0));
    float pmx = max(pure.r, max(pure.g, pure.b));
    return pmx > 1e-4 ? pure * (mx / pmx) : a;
  }
`;

/**
 * 3D Curved Holographic 8-Segment Loading-Spinner Crown / Impact Ring / Boost Ring shader (Premultiplied Alpha).
 * Uses per-petal UV (`floor(vUv.x)/8` = segment index, `fract(vUv.x)` = along petal, `vUv.y` = radial)
 * to draw razor-bright neon borders + translucent luminous holographic magenta interiors — zero flat pastel cardboard!
 * `uParam.x` = age (0..1), `uParam.y` = spinPhase, `uParam.z` = hdrIntensity, `uParam.w` = mode (0=burst,1=continuous,2=gold-kill)
 */
export const SPINNER_FRAG = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vWorldPos;
  ${SUDO_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float phase = uParam.y;
    float hdr = uParam.z;
    float mode = uParam.w;

    float segIdx = floor(vUv.x);
    float segU = (segIdx + 0.5) / 8.0;
    float localU = fract(vUv.x);
    float radV = clamp(vUv.y, 0.0, 1.0);

    // Distance to nearest border of this individual holographic petal (0 at edge -> 0.5 at petal center)
    float edgeU = min(localU, 1.0 - localU);
    float edgeV = min(radV, 1.0 - radV);
    float edgeD = min(edgeU * 1.35, edgeV);
    float border = 1.0 - smoothstep(0.05, 0.24, edgeD);
    float innerRim = 1.0 - smoothstep(0.0, 0.32, radV);

    // Sequential loading-spinner wave chasing around all 8 petals!
    float wave = fract(segU - phase);
    float lead = smoothstep(0.0, 0.82, wave);
    float hotHead = smoothstep(0.66, 0.98, wave);

    vec3 viewDir = normalize(cameraPosition - vWorldPos);
    float rim = pow(1.0 - abs(dot(normalize(vNormalW), viewDir)), 1.5);

    float fade = mode > 0.5 && mode < 1.5 ? 1.0 : (1.0 - smoothstep(0.52, 1.0, age));
    vec3 team = electricTeam(uTeam);
    vec3 acc = fieryAccent(uAccent);
    vec3 primary = mode > 1.5 ? vec3(1.0, 0.64, 0.08) : team;

    // A segment is an outline with a faint tinted pane; only the segment the spinner's wave is on runs hot.
    // Panes that were lit through would stack to a pale wall wherever rings sit above each other.
    vec3 pane = mix(primary * 0.55, acc * 0.7, clamp(innerRim * 0.4 + hotHead * 0.3, 0.0, 0.7));
    vec3 line = mix(primary * 1.15, vec3(1.0, 0.93, 0.9) * 1.9, clamp(hotHead * 0.75 + rim * 0.15, 0.0, 0.85));
    float energy = (0.62 + 0.38 * lead) * fade;
    if (energy < 0.015) discard;
    float open = figureWindow();
    float alpha = mix(0.16 + 0.6 * clamp(uExtra.x, 0.0, 1.0), 0.92, border) * energy * mix(mix(0.1, 0.4, border), 1.0, open);
    gl_FragColor = vec4(mix(pane, line, border) * hdr * alpha, alpha);
    #include <colorspace_fragment>
  }
`;

/**
 * Impact star: thin spikes thrown out from the contact point. They snap out, then let go of the centre and
 * fly outward, so the struck figure is covered for a few frames at most.
 * `uParam.x` = age (0..1), `uParam.z` = intensity. UV.x runs from the centre to the tip, UV.y across.
 */
export const STARBURST_FRAG = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  varying vec2 vUv;
  ${SUDO_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float hdr = uParam.z;
    float along = clamp(vUv.x, 0.0, 1.0);
    float across = abs(vUv.y * 2.0 - 1.0);

    float reach = mix(0.30, 1.0, smoothstep(0.0, 0.16, age));
    float release = smoothstep(0.22, 1.0, age) * 1.05 - 0.04;
    float span = smoothstep(reach, reach - 0.10, along) * smoothstep(release, release + 0.08, along);
    float blade = smoothstep(0.62, 0.3, across) * span;
    if (blade < 0.02) discard;

    vec3 team = electricTeam(uTeam);
    vec3 acc = fieryAccent(uAccent);
    vec3 col = mix(acc * 1.5, team * 1.15, smoothstep(0.22, 0.42, along));
    col = mix(col, team * vec3(0.5, 0.32, 0.66), smoothstep(0.72, 1.0, along));
    col = mix(col, vec3(1.0, 0.95, 0.88) * 2.2, smoothstep(0.10, 0.03, along) + smoothstep(0.16, 0.0, across) * smoothstep(0.4, 0.15, along) * 0.6);

    float alpha = blade * 0.95 * mix(0.2, 1.0, bodyWindow());
    gl_FragColor = vec4(col * hdr * alpha, alpha);
    #include <colorspace_fragment>
  }
`;

/**
 * 3D Sculpted Energy Dome / Volumetric Vertical Ray Curtain / Optical Refraction Ring shader (Premultiplied Alpha).
 * `uParam.x` = age (0..1), `uParam.y` = mode (0=dome, 1=column-continuous, 2=column-burst), `uParam.z` = hdr, `uParam.w` = extra
 */
export const VOLUME_FRAG = /* glsl */ `
  uniform sampler2D uNoise;
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform float uTime;
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vWorldPos;
  ${SUDO_PALETTE_GLSL}

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float hdr = uParam.z;
    float extra = uParam.w;

    vec3 N = normalize(vNormalW);
    vec3 V = normalize(cameraPosition - vWorldPos);
    float ndv = abs(dot(N, V));
    float fresnel = pow(max(1.0 - ndv, 1e-4), 1.85);
    vec3 team = electricTeam(uTeam);
    vec3 acc = fieryAccent(uAccent);

    if (mode == 0) {
      // 3D Energy Blast Dome (R ultimate / E slam): ultra-clean transparent interior + electric magenta Fresnel rim + curved plasma veins!
      float flowA = texture2D(uNoise, vec2(vUv.x * 3.0 + uTime * 0.85, vUv.y * 2.4 - age * 1.4)).r;
      float flowB = texture2D(uNoise, vec2(vUv.x * 5.0 - uTime * 1.15, vUv.y * 3.2 - age * 2.1)).g;
      float veins = smoothstep(0.42, 0.88, flowA * 0.58 + flowB * 0.42);
      float baseRim = smoothstep(0.20, 0.0, 1.0 - vUv.y) * 0.88;
      float topFade = smoothstep(0.0, 0.34, vUv.y);
      float fade = 1.0 - smoothstep(0.45, 1.0, age);
      float rimEdge = pow(fresnel, 2.0);
      float mask = (rimEdge * 0.95 + veins * 0.38 * (0.35 + 0.65 * fresnel) + baseRim * 0.72) * topFade * fade;
      if (mask < 0.012) discard;

      vec3 col = mix(team * 1.35, acc * 1.45, clamp(veins * 0.45 + baseRim * 0.35, 0.0, 0.75));
      col += vec3(1.0, 0.94, 0.92) * pow(fresnel, 3.6) * 0.65;
      gl_FragColor = vec4(col * mask * hdr, clamp(mask * 0.14, 0.0, 0.20));
    } else if (mode == 1 || mode == 2) {
      // 3D Volumetric Vertical Ray Curtain (mode 1 = Uplink channel, mode 2 = Depart/Arrive/Respawn/Kill burst)
      // Uses horizontal cylindrical edge (Vhoriz) + gl_FrontFacing so the front center directly over SUDO's body
      // stays 100% crystal clear while the depth-occluded back wall and left/right cylinder borders glow electric neon!
      float h = vUv.y;
      float topFade = 1.0 - smoothstep(0.72, 1.0, h);
      float botFade = smoothstep(0.0, 0.04, h);
      float n1 = texture2D(uNoise, vec2(vUv.x * 3.0 + uTime * 0.22, h * 0.85 - uTime * 1.65)).r;
      float n2 = texture2D(uNoise, vec2(vUv.x * 6.0 - uTime * 0.34, h * 1.75 - uTime * 2.35)).b;
      float rayA = pow(max(0.0, sin(vUv.x * 6.28318 * 8.0 + uTime * 0.65) * 0.5 + 0.5), 14.0);
      float rayB = pow(max(0.0, sin(vUv.x * 6.28318 * 15.0 - uTime * 1.05 + 1.1) * 0.5 + 0.5), 24.0);
      float rays = rayA * (0.58 + 0.42 * n1) + rayB * (0.85 + 0.15 * n2);
      vec3 vHoriz = normalize(vec3(V.x, 0.0, V.z) + vec3(0.0, 0.0, 1e-4));
      vec3 nHoriz = normalize(vec3(N.x, 0.0, N.z) + vec3(0.0, 0.0, 1e-4));
      float hEdge = pow(clamp(1.0 - abs(dot(nHoriz, vHoriz)), 0.0, 1.0), 2.2);
      float isFront = gl_FrontFacing ? 1.0 : 0.0;
      // Front face: razor-clear window over SUDO's silhouette (0.04 at center -> 1.0 at left/right edges)!
      float frontWindow = mix(0.88, 0.04 + 0.96 * pow(hEdge, 1.6), isFront);
      float edgeCurtain = pow(hEdge, 1.8) * (0.55 + 0.45 * n1);
      float backGlow = (1.0 - isFront) * (mode == 1 ? 0.16 : 0.22 * (1.0 - age)) * (0.55 + 0.45 * n1);
      float shell = backGlow + edgeCurtain * (mode == 1 ? 0.85 : 0.92) + rays * (mode == 1 ? 1.05 : 1.15) * frontWindow;
      float fade = mode == 1 ? (0.66 + 0.34 * extra) : (1.0 - smoothstep(0.45, 1.0, age));
      float mask = shell * topFade * botFade * fade * (mode == 1 ? 0.52 : 0.62);
      if (mask < 0.01) discard;

      vec3 col = mix(team * 1.38, acc * 1.48, clamp(rayB * 0.68 + n2 * 0.22, 0.0, 0.72));
      col += vec3(1.0, 0.94, 0.92) * clamp(rayB * 0.48 * frontWindow, 0.0, 0.58);
      gl_FragColor = vec4(col * mask * hdr, clamp(mask * 0.04, 0.0, 0.07));
    }
    #include <colorspace_fragment>
  }
`;

/**
 * Lance and tether: a hot line in a hard-edged team-coloured sheath, with side strands as thin lines.
 * `uParam.x` = age (0..1), `uParam.y` = mode (0 = held lance, 1 = snap that collapses to its line), `uParam.z` = intensity.
 */
export const BEAM_FRAG = /* glsl */ `
  uniform sampler2D uNoise;
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform float uTime;
  varying vec2 vUv;
  ${SUDO_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float mode = uParam.y;
    float hdr = uParam.z;
    float along = vUv.x;
    float across = abs(vUv.y * 2.0 - 1.0);
    float flow = texture2D(uNoise, vec2(along * 1.8 - uTime * 3.1, vUv.y * 0.9)).r;

    float collapse = mode < 0.5 ? 1.0 : 1.0 - smoothstep(0.25, 1.0, age);
    float ends = smoothstep(0.0, 0.03, along) * smoothstep(1.0, 0.97, along);
    float width = mix(0.45, 1.0, along) * collapse * (0.86 + 0.28 * flow);
    float sheath = smoothstep(width, width * 0.86, across) * ends;
    float line = smoothstep(width * 0.30, width * 0.16, across) * ends;
    if (sheath < 0.02) discard;

    vec3 team = electricTeam(uTeam);
    vec3 acc = fieryAccent(uAccent);
    vec3 col = mix(team * vec3(0.5, 0.32, 0.66), team * 1.15, smoothstep(width * 0.95, width * 0.70, across));
    col = mix(col, acc * 1.35, smoothstep(width * 0.55, width * 0.42, across) * step(0.35, flow));
    col = mix(col, vec3(1.0, 0.94, 0.88) * 2.4, line);

    float alpha = sheath * 0.92 * mix(mix(0.15, 0.5, line), 1.0, bodyWindow());
    gl_FragColor = vec4(col * hdr * alpha, alpha);
    #include <colorspace_fragment>
  }
`;

/**
 * Translucent Holographic SUDO Afterimage Ghost shader (Dash launch silhouette — real SkinnedMesh snapshot!).
 * Electric magenta holographic wireframe-scanline silhouette with blazing crisp rim contour (keyart/dash.png!).
 */
export const GHOST_FRAG = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam; // x=age, y=hdr
  uniform float uTime;
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vWorldPos;
  ${SUDO_PALETTE_GLSL}

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float hdr = uParam.y;
    vec3 N = normalize(vNormalW);
    vec3 V = normalize(cameraPosition - vWorldPos);
    float fresnel = pow(max(1.0 - abs(dot(N, V)), 1e-4), 1.45);
    float scan = 0.65 + 0.35 * sin(vWorldPos.y * 58.0 - uTime * 22.0);
    float fade = 1.0 - smoothstep(0.45, 1.0, age);
    float mask = (0.34 + 0.66 * fresnel) * scan * fade;
    if (mask < 0.015) discard;

    vec3 team = electricTeam(uTeam);
    vec3 acc = fieryAccent(uAccent);
    vec3 bodyCol = team * (0.85 + 0.75 * fresnel);
    vec3 rimCol = mix(acc * 1.55, vec3(1.0, 0.92, 0.98) * 1.95, pow(fresnel, 1.7));
    vec3 col = mix(bodyCol, rimCol, smoothstep(0.32, 0.82, fresnel));

    gl_FragColor = vec4(col * mask * hdr, clamp(mask * 0.28, 0.0, 0.38));
    #include <colorspace_fragment>
  }
`;

/**
 * Layered Animated Ground Seal / Circuit Decal / Dash Chevron Track shader (Premultiplied Alpha).
 * Preserves 100% exact gameplay boundaries while matching the rich neon holographic seals across all key image targets:
 *   0 = R Ultimate full intricate circuit seal + 3 embedded mini 8-segment spinners + key-paw glyphs
 *   1 = E Slam cracked electric fracture crater + glowing fiery 8-segment spinner core
 *   2 = W Cone sweeping holographic circuit sector slice with crisp double perimeter & fan ribs
 *   3 = Dash glowing stacked forward neon chevron track (>>>)
 *   4 = Uplink intricate radial countdown seal + fiery 8-segment core + 4 cardinal key-paw filigree glyphs
 *   5 = Kill ("Ticket closed!" golden key-paw seal) / Respawn (paw re-boot seal) / Death (fracturing glitch seal)
 */
export const GROUND_SEAL_FRAG = /* glsl */ `
  uniform sampler2D uNoise;
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam; // x=age, y=mode, z=hdr, w=fade
  uniform vec4 uExtra; // mode-specific parameters
  uniform float uTime;
  varying vec2 vUv;
  ${SUDO_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}

  const float TAU = 6.2831853;
  float fill(float d) { return 1.0 - smoothstep(0.0, max(fwidth(d) * 1.4, 0.004), d); }

  // Crisp SDF for SUDO's emblem: key crossed with a cat's paw!
  float keyPawGlyph(vec2 q) {
    float bow = abs(length(q - vec2(-0.26, 0.0)) - 0.16) - 0.045;
    float shaft = max(abs(q.y) - 0.042, abs(q.x - 0.08) - 0.23);
    float t1 = max(abs(q.x - 0.18) - 0.036, abs(q.y + 0.095) - 0.075);
    float t2 = max(abs(q.x - 0.27) - 0.036, abs(q.y + 0.085) - 0.065);
    float keySdf = min(min(bow, shaft), min(t1, t2));
    float pad = length((q - vec2(0.05, 0.22)) * vec2(0.84, 1.15)) - 0.115;
    float toe1 = length(q - vec2(-0.075, 0.35)) - 0.048;
    float toe2 = length(q - vec2(0.05, 0.38)) - 0.052;
    float toe3 = length(q - vec2(0.175, 0.35)) - 0.048;
    float pawSdf = min(pad, min(toe1, min(toe2, toe3)));
    return min(keySdf, pawSdf);
  }

  // Crisp standalone cat paw print emblem (used on Respawn re-boot seal in keyart/respawn.png!)
  float catPawGlyph(vec2 q) {
    float pad = length((q - vec2(0.0, -0.08)) * vec2(0.80, 1.12)) - 0.22;
    float toe1 = length(q - vec2(-0.24, 0.14)) - 0.085;
    float toe2 = length(q - vec2(-0.08, 0.26)) - 0.092;
    float toe3 = length(q - vec2(0.09, 0.26)) - 0.092;
    float toe4 = length(q - vec2(0.24, 0.14)) - 0.085;
    return min(pad, min(min(toe1, toe2), min(toe3, toe4)));
  }

  // Mini 8-segment loading spinner SDF at any local 2D point q (radius ~ 1)
  float miniSpinner(vec2 q, float spinTime) {
    float r = length(q);
    float a = fract((atan(q.y, q.x) + TAU) / TAU);
    float sp = fract(a * 8.0 - spinTime);
    float seg = smoothstep(0.10, 0.17, sp) * (1.0 - smoothstep(0.83, 0.90, sp));
    return fill(abs(r - 0.68) - 0.28) * seg;
  }

  void main() {
    vec2 p = vUv * 2.0 - 1.0;
    float r = length(p);
    float ang = atan(p.y, p.x);
    float uAng = fract((ang + TAU) / TAU);

    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float hdr = uParam.z;
    float fade = uParam.w;

    float nFlow = texture2D(uNoise, p * 0.65 + vec2(uTime * 0.18, -uTime * 0.12)).r;
    vec3 team = electricTeam(uTeam);
    vec3 acc = fieryAccent(uAccent);
    float mask = 0.0;
    float lineWeight = 0.0;
    float hot = 0.0;
    float accentMix = 0.0;

    if (mode == 0) {
      // R ULTIMATE (keyart/ultimate.png!): Rich glowing exact-radius circuit seal + 3 embedded mini spinners + inner spinner + key-paw glyphs!
      if (r > 1.02) discard;
      float e = 1.0 - pow(1.0 - min(1.0, age * 2.4), 3.0);
      float outerEdge = max(fill(abs(r - 0.965) - 0.022), fill(abs(r - 0.915) - 0.011) * 0.85);
      float outerGlow = exp(-pow((r - 0.95) * 11.0, 2.0)) * 0.88;
      // Inner 8-segment spinner right around SUDO
      float spinAng = fract(uAng * 8.0 - uTime * 0.72);
      float segMask = smoothstep(0.11, 0.17, spinAng) * (1.0 - smoothstep(0.83, 0.89, spinAng));
      float innerSpinner = fill(abs(r - 0.34) - 0.052) * segMask;
      // Concentric circuit rings + 24 crisp radial circuit traces & outer data notches
      float ringA = fill(abs(r - 0.54) - 0.012);
      float ringB = fill(abs(r - 0.78) - 0.015);
      float ticks = step(0.55, fract(uAng * 32.0 + uTime * 0.15)) * fill(abs(r - 0.86) - 0.028) * 0.78;
      float traces = fill(abs(fract(uAng * 24.0 + 0.03) - 0.5) * r * 1.45 - 0.009) * step(0.38, r) * step(r, 0.92) * (0.48 + 0.52 * nFlow);
      // 3 glowing miniature 8-segment spinner medallions embedded at 120-degree intervals (signature detail in keyart/ultimate.png!)
      float triA = mod(ang + TAU + 1.0472, 2.0944) - 1.0472;
      vec2 triP = vec2(cos(triA), sin(triA)) * r;
      float medSpin = miniSpinner((triP - vec2(0.64, 0.0)) / 0.145, uTime * 0.95);
      // 3 crisp key-and-cat-paw emblems between the medallions
      float triB = mod(ang + TAU + 2.0944, 2.0944) - 1.0472;
      vec2 triQ = vec2(cos(triB), sin(triB)) * r;
      float glyph = fill(keyPawGlyph((triQ - vec2(0.66, 0.0)) / 0.16));
      // Expanding radial pulse wave
      float waveR = mix(0.20, 0.98, e);
      float wave = exp(-pow((r - waveR) * 14.0, 2.0)) * (1.0 - age);
      // Subtle translucent magenta floor energy wash (keeps enemies & dark street razor sharp!)
      float baseWash = (1.0 - smoothstep(0.84, 0.98, r)) * (0.02 + 0.05 * nFlow) * (1.0 - age * 0.48);

      lineWeight = max(max(outerEdge, max(innerSpinner, medSpin)), max(max(ringA * 0.8, ringB * 0.9), max(max(ticks, traces * 0.72), glyph * 0.95)));
      mask = max(max(lineWeight, max(outerGlow, wave)), baseWash) * fade;
      accentMix = clamp(innerSpinner * 0.72 + medSpin * 0.65 + glyph * 0.90 + wave * 0.55 + ringB * 0.35, 0.0, 1.0);
      hot = clamp(outerEdge * 0.55 + innerSpinner * 0.62 + medSpin * 0.75 + wave * 0.72, 0.0, 1.0);
    } else if (mode == 1) {
      // E SLAM (keyart/e_circle.png!): Exact-radius crisp jagged electric fracture crater + fiery golden 8-segment core
      // + transparent dark interior so enemies standing inside the crater stay 100% razor clear!
      if (r > 1.02) discard;
      float e = 1.0 - pow(1.0 - min(1.0, age * 2.8), 3.0);
      float outerRing = max(fill(abs(r - 0.96) - mix(0.026, 0.015, age)), fill(abs(r - 0.87) - 0.011) * 0.85);
      float outerGlow = exp(-pow((r - 0.95) * 16.0, 2.0)) * 0.72;
      // Sharp branching electric-magenta lightning fracture cracks radiating from core to outer rim!
      float jag1 = 0.09 * sin(r * 19.0 + nFlow * 5.6);
      float jag2 = 0.07 * cos(r * 28.0 - nFlow * 4.8);
      float c1 = fill(abs(fract(uAng * 12.0 + jag1) - 0.5) * r * 1.15 - mix(0.022, 0.009, r)) * step(0.24, r) * step(r, 0.95);
      float c2 = fill(abs(fract(uAng * 18.0 + jag2 + 0.33) - 0.5) * r * 1.25 - mix(0.014, 0.007, r)) * step(0.36, r) * step(r, 0.92) * 0.80;
      float cracks = max(c1, c2);
      // Blazing fiery golden-apricot 8-segment spinner core right at center of slam crater
      float coreSpin = miniSpinner(p / 0.36, uTime * 0.55);
      float coreRim = fill(abs(r - 0.38) - 0.016);
      float centerGlow = exp(-r * r * 11.0) * 0.42 * (1.0 - age * 0.62);
      float shock = exp(-pow((r - mix(0.18, 0.96, e)) * 18.0, 2.0)) * (1.0 - age) * 0.65;
      float scorch = (1.0 - smoothstep(0.66, 0.98, r)) * 0.06 * (1.0 - age * 0.55) * (0.45 + 0.55 * nFlow);

      lineWeight = max(max(outerRing, max(cracks, coreSpin)), coreRim);
      mask = max(max(lineWeight, max(outerGlow, max(centerGlow, shock))), scorch) * fade;
      accentMix = clamp(coreSpin * 0.94 + coreRim * 0.80 + centerGlow * 0.75 + cracks * 0.28, 0.0, 0.96);
      hot = clamp(coreSpin * 0.52 + centerGlow * 0.48 + shock * 0.52 + cracks * 0.35, 0.0, 0.72);
    } else if (mode == 2) {
      // W CONE (keyart/w_cone.png!): Ultra-crisp etched holographic circuit sector with double neon arc, ticks,
      // straight border rails & transparent dark interior so fiery sweeping ribbons & enemy figures pop with high contrast!
      float halfA = max(0.25, uExtra.x);
      float cAng = abs(atan(p.x, -p.y));
      if (r > 1.02 || cAng > halfA + 0.06) discard;
      float inSector = fill(cAng - halfA) * fill(r - 0.985);
      float edgeArc = max(fill(abs(r - 0.965) - 0.018), fill(abs(r - 0.915) - 0.009) * 0.85) * fill(cAng - halfA);
      float arcGlow = exp(-pow((r - 0.95) * 18.0, 2.0)) * inSector * 0.72;
      float ticks = step(0.56, fract((cAng / halfA) * 18.0)) * fill(abs(r - 0.938) - 0.018) * inSector * 0.78;
      float sideEdge = fill(abs(cAng - halfA) * max(r, 0.14) - 0.016) * fill(r - 0.985) * step(0.08, r);
      float sweepWave = exp(-pow((r - mix(0.28, 0.96, min(1.0, age * 2.2))) * 16.0, 2.0)) * inSector * 0.55;
      float fanRibs = 0.0;
      float wash = inSector * (0.015 + 0.03 * nFlow) * (1.0 - age * 0.55);

      lineWeight = max(max(edgeArc, sideEdge), max(ticks, fanRibs));
      mask = max(max(lineWeight, max(arcGlow, sweepWave)), wash) * fade;
      accentMix = clamp(sweepWave * 0.65 + edgeArc * 0.42 + fanRibs * 0.45, 0.0, 0.82);
      hot = clamp(edgeArc * 0.42 + sideEdge * 0.35 + sweepWave * 0.45, 0.0, 0.65);
    } else if (mode == 3) {
      // DASH (keyart/dash.png!): Sleek crisp stacked FORWARD-POINTING electric-magenta neon chevrons (>>>>) ahead of SUDO!
      float laneW = abs(p.x);
      if (laneW > 0.86) discard;
      float along = (1.0 - p.y) * 0.5; // 0 = start (-Z), 1 = destination (+Z)
      float chevPhase = fract((along + laneW * 0.42) * 3.8 - uTime * 3.4);
      float chevBody = fill(abs(chevPhase - 0.5) - 0.115) * smoothstep(0.74, 0.54, laneW) * smoothstep(0.05, 0.16, along) * smoothstep(0.98, 0.86, along);
      float chevGlow = exp(-pow((chevPhase - 0.5) * 6.2, 2.0)) * smoothstep(0.78, 0.36, laneW) * smoothstep(0.04, 0.16, along) * smoothstep(0.98, 0.84, along) * 0.72;
      // Subtle bright forward tip along centerline (stays rich electric magenta, never clips to white bar!)
      float centerBoost = exp(-laneW * laneW * 12.0) * chevBody;
      float wash = exp(-laneW * laneW * 6.5) * (0.10 + 0.20 * nFlow) * smoothstep(0.05, 0.18, along) * (1.0 - age * 0.45);

      lineWeight = chevBody;
      mask = max(max(chevBody, chevGlow), wash) * fade;
      accentMix = clamp(centerBoost * 0.48 + chevBody * 0.18, 0.0, 0.65);
      hot = clamp(centerBoost * 0.52 + chevBody * 0.24, 0.0, 0.65);
    } else if (mode == 4) {
      // UPLINK (keyart/uplink.png!): Intricate concentric radial countdown seal + fiery 8-segment inner spinner + 4 cardinal key-paw filigree!
      if (r > 1.02) discard;
      float progress = clamp(uExtra.x, 0.0, 1.0);
      float ant = clamp(uExtra.y, 0.0, 1.0);
      float enemy = step(0.5, uExtra.z);
      float cwAng = fract((atan(p.x, -p.y) + TAU) / TAU);

      float track = fill(abs(r - 0.76) - 0.028) * 0.42;
      float filled = step(cwAng, max(0.02, progress));
      float progArc = fill(abs(r - 0.76) - mix(0.048, 0.068, ant)) * filled;
      // Bold glowing inner 8-segment spinner ring (bright fiery apricot-magenta core!)
      float sp = fract(uAng * 8.0 - uTime * (0.58 + progress * 0.95));
      float spSeg = smoothstep(0.09, 0.15, sp) * (1.0 - smoothstep(0.85, 0.91, sp));
      float innerSpin = fill(abs(r - 0.46) - 0.105) * spSeg;
      float innerRing = fill(abs(r - 0.31) - 0.016);
      // Outer arcane-tech circuit ring + 32 fine telemetry ticks
      float outerRing = max(fill(abs(r - 0.91) - 0.018), fill(abs(r - 0.96) - 0.010) * 0.8);
      float ticks = step(0.58, fract(uAng * 24.0 + uTime * 0.22)) * fill(abs(r - 0.85) - 0.028) * 0.8;
      // 4 crisp golden-apricot key-and-paw emblems positioned cleanly on the cardinal outer ring!
      float symA = mod(ang + TAU + 0.7854, 1.5708) - 0.7854;
      vec2 symP = vec2(cos(symA), sin(symA)) * r;
      float glyph = fill(keyPawGlyph((symP - vec2(0.84, 0.0)) / 0.165)) * 0.95;
      float warn = 0.0;
      if (enemy > 0.5) {
        float cA = abs(fract(uAng * 4.0 + 0.125) - 0.5) * 2.0;
        float rW = mix(0.98, 0.82, fract(uTime * 2.0));
        warn = fill(abs(r - rW) - 0.038) * step(0.52, cA);
      }
      float squeeze = ant > 0.01 ? fill(abs(r - mix(0.72, 0.24, ant * ant)) - 0.048) * ant : 0.0;
      // Keep center directly around SUDO's boots clean dark contrast (like keyart/uplink.png!)
      float coreGlow = smoothstep(0.18, 0.38, r) * exp(-pow((r - 0.48) * 5.2, 2.0)) * (0.18 + 0.18 * progress + 0.18 * ant);

      lineWeight = max(max(max(track, progArc), max(innerSpin, innerRing)), max(max(outerRing, ticks), max(glyph, max(warn, squeeze))));
      mask = max(lineWeight, coreGlow) * fade;
      accentMix = clamp(innerSpin * 0.78 + glyph * 0.96 + squeeze * 0.82 + coreGlow * 0.35, 0.0, 0.92);
      hot = clamp(innerSpin * 0.36 + progArc * (0.30 + 0.35 * ant) + squeeze * 0.68, 0.0, 0.58);
    } else {
      // Mode 5: sub=0 Kill ("Ticket closed!" golden key-paw stamp), sub=1 Respawn (paw re-boot seal), sub=2 Death (fractured disconnect seal)
      if (r > 1.02) discard;
      float sub = uExtra.x;
      float e = 1.0 - pow(1.0 - min(1.0, age * 2.3), 3.0);
      if (sub < 0.5) {
        // KILL (keyart/kill.png!): Electric-magenta outer circuit seal + blazing golden 8-segment ring + large golden key-paw center stamp!
        float sp = fract(uAng * 8.0 - uTime * 0.65);
        float seg = smoothstep(0.11, 0.17, sp) * (1.0 - smoothstep(0.83, 0.89, sp));
        float ring = fill(abs(r - 0.64) - 0.105) * seg;
        float innerRim = fill(abs(r - 0.49) - 0.018);
        float outerRim = max(fill(abs(r - 0.84) - 0.020), fill(abs(r - 0.94) - 0.014) * 0.85);
        // Large unmistakable center golden key-and-cat-paw emblem!
        float stamp = fill(keyPawGlyph(p / 0.62));
        float radialRays = fill(abs(fract(uAng * 12.0) - 0.5) * r * 1.4 - 0.011) * step(0.72, r) * step(r, 0.96) * 0.78;
        float glow = exp(-r * r * 4.5) * (1.0 - age * 0.45) * 0.34;
        lineWeight = max(max(ring, stamp), max(max(innerRim, outerRim), radialRays));
        mask = max(lineWeight, glow) * fade;
        accentMix = clamp(ring * 0.94 + stamp * 0.98 + innerRim * 0.65 + glow * 0.55, 0.0, 1.0);
        hot = clamp(stamp * 0.72 + ring * 0.48 + glow * 0.28, 0.0, 0.76);
      } else if (sub < 1.5) {
        // RESPAWN / ARRIVAL (keyart/respawn.png!): Multi-ring magenta & apricot 8-segment re-boot seal + bold cat-paw medallion at front!
        float sp = fract(uAng * 8.0 - uTime * 0.75);
        float seg = smoothstep(0.10, 0.16, sp) * (1.0 - smoothstep(0.84, 0.90, sp));
        float innerSpin = fill(abs(r - 0.44) - 0.082) * seg;
        float midRing = fill(abs(r - 0.68) - 0.022);
        float outerRing = max(fill(abs(r - 0.88) - 0.020), fill(abs(r - 0.96) - 0.012) * 0.78);
        float ticks = step(0.55, fract(uAng * 24.0 + uTime * 0.25)) * fill(abs(r - 0.78) - 0.032) * 0.84;
        // Bold crisp cat-paw medallion stamped cleanly at the front (+Z -> p.y = -0.68) matching keyart/respawn.png!
        float paw = fill(catPawGlyph((p - vec2(0.0, -0.68)) / 0.26));
        float pawRing = fill(abs(length(p - vec2(0.0, -0.68)) - 0.16) - 0.016);
        // Keep direct center under SUDO's boots dark-contrasting so her silhouette shines razor sharp!
        float glow = smoothstep(0.20, 0.42, r) * exp(-pow((r - 0.48) * 4.5, 2.0)) * (0.28 + 0.24 * (1.0 - age));
        lineWeight = max(max(innerSpin, max(paw, pawRing)), max(max(midRing, outerRing), ticks));
        mask = max(lineWeight, glow) * fade;
        accentMix = clamp(innerSpin * 0.82 + paw * 0.96 + pawRing * 0.75 + midRing * 0.45, 0.0, 0.96);
        hot = clamp(innerSpin * 0.48 + paw * 0.78 + outerRing * 0.36, 0.0, 0.72);
      } else {
        // DEATH (keyart/death.png!): Fracturing electric-magenta & crimson 8-segment spinner ring + jagged breaking spiderweb cracks!
        float jitter = 0.07 * sin(uAng * 24.0 + age * 10.0);
        float sp = fract(uAng * 8.0 - age * 0.30);
        float seg = smoothstep(0.13, 0.20, sp) * (1.0 - smoothstep(0.76, 0.83, sp));
        float rRing = mix(0.48, 0.72, e) + jitter * step(0.5, fract(uAng * 8.0));
        float ring = fill(abs(abs(r - rRing) - mix(0.09, 0.045, age)) - 0.012) * seg;
        float cracks = fill(abs(fract(uAng * 14.0 + 0.09 * sin(r * 18.0 + nFlow * 4.5)) - 0.5) * r * 1.15 - 0.016) * step(0.26, r) * step(r, 0.96);
        float glitchArc = fill(abs(r - mix(0.58, 0.94, e)) - 0.018) * step(0.32, fract(uAng * 12.0 + nFlow * 3.0));
        float glow = smoothstep(0.22, 0.46, r) * exp(-pow((r - 0.54) * 3.8, 2.0)) * (1.0 - age * 0.55) * 0.16;
        // The fallen figure lies in the middle: the seal starts outside it.
        float lying = smoothstep(0.32, 0.5, r);
        lineWeight = max(max(ring, cracks * 0.7), glitchArc) * lying;
        mask = max(lineWeight, glow * lying) * fade;
        accentMix = clamp(ring * 0.35 + cracks * 0.65, 0.0, 0.85);
        hot = clamp(ring * 0.52 + cracks * 0.34, 0.0, 0.68);
      }
    }

    if (mask < 0.01) discard;
    vec3 finalCol = mix(team * 1.12, acc * 1.3, accentMix);
    finalCol = mix(finalCol, vec3(1.0, 0.95, 0.9) * 1.7, hot * hot * 0.38);

    // Inside a team ring and under a body the seal stands back, so the pavement stays dark there and the ring reads.
    float open = mix(0.1, 1.0, figureWindow());
    vec3 premulRgb = finalCol * mask * hdr * open;
    float occAlpha = clamp(lineWeight * 0.42 + mask * 0.10, 0.0, 0.52) * open;
    gl_FragColor = vec4(premulRgb, occAlpha);
    #include <colorspace_fragment>
  }
`;
