// Procedural SDF GLSL shaders for Uplink channel rings, interrupt fractures, pull-up extraction beams,
// lingering after-image bands, and base re-entry pad arrival effects. Matches Cyberlane's flat vector style.

export const UPLINK_VERT = /* glsl */ `
  attribute vec3 aPos;
  attribute vec3 aAxisX;
  attribute vec3 aAxisY;
  attribute vec4 aColor;
  attribute vec4 aParams; // mode (0=channel,1=break,2=depart,3=arrive), progressOrT, extra, flags
  varying vec2 vP;
  varying vec4 vColor;
  varying vec4 vParams;
  void main() {
    vP = position.xy * 2.0;
    vColor = aColor;
    vParams = aParams;
    vec3 w = aPos + aAxisX * vP.x + aAxisY * vP.y;
    gl_Position = projectionMatrix * viewMatrix * vec4(w, 1.0);
  }
`;

export const UPLINK_GROUND_FRAG = /* glsl */ `
  varying vec2 vP;
  varying vec4 vColor;
  varying vec4 vParams;
  uniform float uTime;
  const float TAU = 6.2831853;
  float fill(float d) { return 1.0 - smoothstep(0.0, max(fwidth(d) * 1.5, 1e-4), d); }

  void main() {
    vec2 p = vP;
    int mode = int(vParams.x + 0.5);
    float val = clamp(vParams.y, 0.0, 1.0);
    float extra = vParams.z;
    float enemy = step(0.5, vParams.w);
    float r = length(p);
    // Clockwise angle starting from top (0..1) so radial progress fills cleanly like a countdown dial.
    float ang = fract((atan(p.x, -p.y) + TAU) / TAU);
    vec3 col = vColor.rgb;
    float alpha = 0.0;
    float darkHalo = 0.0;

    if (mode == 0) {
      // Active channel: radial progress arc + outer telemetry ticks + enemy interrupt chevrons + final anticipation lock.
      float progress = val;
      float ant = clamp(extra, 0.0, 1.0);
      float pulse = 0.85 + 0.15 * sin(uTime * (6.0 + progress * 10.0));

      // Subtle dark contrast collar so the ring pops on bright reflective asphalt.
      darkHalo = fill(abs(r - 0.72) - 0.16) * 0.42;

      // Dim guide track showing total ring circumference.
      float track = fill(abs(r - 0.72) - 0.042) * 0.28;

      // Filled progress arc in team colour with bright white cursor pip at its leading edge.
      float filledMask = step(ang, max(0.015, progress));
      float progRing = fill(abs(r - 0.72) - mix(0.068, 0.092, ant)) * filledMask;
      float tipDelta = abs(ang - progress);
      tipDelta = min(tipDelta, 1.0 - tipDelta);
      float tipPip = fill(length(vec2(tipDelta * TAU * 0.72, r - 0.72)) - 0.085) * step(0.01, progress);

      // 12 crisp rotating outer telemetry ticks.
      float ticks = step(0.68, fract(ang * 12.0 - uTime * (0.18 + progress * 0.45))) * fill(abs(r - 0.88) - 0.036);

      // Enemy interrupt warning: 4 bold pulsing cardinal chevrons marching inward.
      float warn = 0.0;
      if (enemy > 0.5) {
        float cAng = fract(ang * 4.0 + 0.125);
        float cEdge = abs(cAng - 0.5) * 2.0;
        float rWarn = mix(0.96, 0.84, fract(uTime * 1.8));
        warn = fill(abs(r - rWarn) - 0.045) * step(0.55, cEdge) * (0.75 + 0.25 * sin(uTime * 14.0));
      }

      // Final anticipation squeeze ring tightening onto the Operative's feet right before pull-up.
      float squeeze = 0.0;
      if (ant > 0.01) {
        float rSq = mix(0.66, 0.24, ant * ant);
        squeeze = fill(abs(r - rSq) - mix(0.03, 0.075, ant)) * ant;
      }

      float bright = max(max(progRing, ticks * 0.85), max(warn, squeeze));
      alpha = max(max(track, bright), tipPip);
      col = mix(col, vec3(1.0), clamp(tipPip * 0.92 + squeeze * 0.75 + progRing * ant * 0.55, 0.0, 1.0));
      alpha *= pulse;
    } else if (mode == 1) {
      // Channel broken: jagged 6-shard fracture expanding outward + sharp central X crackle.
      float t = val;
      float e = 1.0 - (1.0 - t) * (1.0 - t);
      float R = mix(0.68, 1.08, e);
      float shard = step(0.36, fract(ang * 6.0 + t * 0.25));
      float jitter = 0.06 * sin(ang * 18.0 + t * 22.0);
      float ring = fill(abs(r - (R + jitter)) - mix(0.09, 0.015, t)) * shard;
      // Crisp interrupt cross flashing briefly at the feet.
      vec2 q = abs(vec2(p.x + p.y, p.x - p.y) * 0.7071);
      float crossBar = fill(max(min(q.x, q.y) - mix(0.06, 0.015, t), max(q.x, q.y) - mix(0.52, 0.78, e)));
      float strobe = 0.65 + 0.35 * step(0.4, fract(t * 9.0));
      alpha = max(ring, crossBar * (1.0 - t * 0.7)) * (1.0 - t * t) * strobe;
      col = mix(col, vec3(1.0, 0.35, 0.35), 0.45 * (1.0 - t));
      col = mix(col, vec3(1.0), crossBar * 0.65);
    } else if (mode == 2) {
      // Departure snap: outer ring collapses sharply inward into a white pinpoint + thin echo ring.
      float t = val;
      float e = 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
      float snapR = mix(0.86, 0.06, min(1.0, t * 2.4));
      float collapse = fill(abs(r - snapR) - mix(0.10, 0.02, t)) * (1.0 - smoothstep(0.35, 0.75, t));
      float core = fill(r - mix(0.48, 0.04, e)) * (1.0 - t);
      float echo = fill(abs(r - mix(0.28, 0.96, e)) - mix(0.06, 0.012, t)) * (1.0 - t * t);
      alpha = max(max(collapse, core), echo * 0.85);
      col = mix(col, vec3(1.0), clamp(core * 0.90 + collapse * 0.60, 0.0, 1.0));
    } else {
      // Arrival on base re-entry pad: outer ring settles smoothly onto pad rim + inner touchdown ripple.
      float t = val;
      float e = 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
      float outerR = mix(0.96, 0.70, e);
      float outer = fill(abs(r - outerR) - mix(0.085, 0.022, t));
      float rippleR = mix(0.16, 0.92, e);
      float ripple = fill(abs(r - rippleR) - mix(0.075, 0.015, t)) * (1.0 - t);
      float ticks = step(0.66, fract(ang * 8.0 + t * 0.35)) * fill(abs(r - outerR) - 0.11) * (1.0 - t);
      float padFlash = fill(r - mix(0.55, 0.15, e)) * 0.38 * (1.0 - t);
      alpha = max(max(outer, ripple), max(ticks * 0.7, padFlash)) * (1.0 - t * t);
      col = mix(col, vec3(1.0), clamp(ripple * 0.65 + padFlash, 0.0, 1.0));
    }

    float finalAlpha = max(alpha, darkHalo * (1.0 - alpha)) * vColor.a;
    vec3 finalCol = mix(vec3(0.04, 0.05, 0.09), col, clamp(alpha / max(finalAlpha, 1e-4), 0.0, 1.0));
    if (finalAlpha < 0.004) discard;
    gl_FragColor = vec4(finalCol, finalAlpha);
    #include <colorspace_fragment>
  }
`;

export const UPLINK_BEAM_FRAG = /* glsl */ `
  varying vec2 vP;
  varying vec4 vColor;
  varying vec4 vParams;
  uniform float uTime;
  float fill(float d) { return 1.0 - smoothstep(0.0, max(fwidth(d) * 1.5, 1e-4), d); }

  void main() {
    // vP.x in [-1, 1], vP.y in [-1, 1] -> h in [0, 1] from ground to beam top.
    float x = abs(vP.x);
    float h = (vP.y + 1.0) * 0.5;
    int mode = int(vParams.x + 0.5);
    float val = clamp(vParams.y, 0.0, 1.0);
    float extra = vParams.z;
    vec3 col = vColor.rgb;
    float alpha = 0.0;
    float white = 0.0;

    if (mode == 0) {
      // Active channel column: vertical tether line + rising scan collar + streaming upward chevrons.
      float progress = val;
      float ant = clamp(extra, 0.0, 1.0);
      float topFade = 1.0 - smoothstep(0.68, 1.0, h);
      float botFade = smoothstep(0.0, 0.04, h);

      // Tall crisp vertical uplink tether line rising from above the head so players read "leaving up the line" without obscuring the body.
      float bodyClear = smoothstep(0.30, 0.44, h);
      float lineW = mix(0.068, 0.13, ant) * mix(1.10, 0.45, h);
      float tether = fill(x - lineW) * mix(0.55, 0.95, progress) * topFade * mix(0.18, 1.0, bodyClear);

      // Outer vertical containment rails framing the figure on left and right.
      float railR = mix(0.68, 0.38, ant);
      float rails = fill(abs(x - railR) - 0.030) * (1.0 - smoothstep(0.34 + progress * 0.32, 0.74, h)) * 0.62;

      // Hollow rising scan collar framing the silhouette edges (leaves the figure's gesture unobstructed in the centre).
      float collarH = mix(0.05, 0.48, progress);
      float edgeBracket = mix(0.16, 1.0, smoothstep(0.26, 0.46, x));
      float collar = fill(abs(h - collarH) - mix(0.015, 0.024, ant)) * fill(x - mix(0.76, 0.50, ant)) * edgeBracket;
      float fillWash = fill(x - railR) * step(h, collarH) * smoothstep(collarH - 0.14, collarH, h) * 0.18 * edgeBracket;

      // Upward-marching telemetry chevrons streaming skyward above the figure.
      float speed = 1.2 + progress * 2.2;
      float chevPhase = fract(h * 5.0 - uTime * speed);
      float chev = fill(abs(chevPhase - 0.5 + x * 0.34) - 0.050) * fill(x - 0.44) * smoothstep(0.28, 0.44, h) * (1.0 - smoothstep(0.52, 0.94, h)) * 0.72;

      alpha = max(max(tether, rails), max(max(collar, fillWash), chev)) * botFade;
      white = clamp(collar * 0.80 + tether * (0.45 + ant * 0.5), 0.0, 1.0);
    } else if (mode == 1) {
      // Break collapse: glitch scanlines dropping downward and dissipating.
      float t = val;
      float dropH = mix(0.55, 0.05, t);
      float bands = step(0.42, fract(h * 11.0 + t * 6.5));
      float body = fill(x - mix(0.58, 0.82, t)) * step(h, dropH) * bands;
      alpha = body * (1.0 - t * t) * 0.85;
      col = mix(col, vec3(1.0, 0.38, 0.38), 0.40);
      white = 0.35 * (1.0 - t);
    } else if (mode == 2) {
      // Departure: razor-bright pull-up extraction beam + rising holographic silhouette after-image!
      float t = val;
      float e = 1.0 - (1.0 - t) * (1.0 - t);
      float beamW = mix(0.48, 0.04, e) * mix(1.0, 0.65, h);
      float beam = fill(x - beamW) * (1.0 - smoothstep(0.75, 1.0, h)) * (1.0 - t * t);
      float coreBeam = fill(x - beamW * 0.38) * (1.0 - t);

      // Rising silhouette after-image bands lingering where the Operative just stood and zipping skyward.
      float ghostBase = mix(0.02, 0.58, e);
      float ghostTop = ghostBase + mix(0.28, 0.42, e);
      float inGhostY = smoothstep(ghostBase, ghostBase + 0.03, h) * (1.0 - smoothstep(ghostTop - 0.04, ghostTop, h));
      float ghostFrac = clamp((h - ghostBase) / max(0.05, ghostTop - ghostBase), 0.0, 1.0);
      // Tapered torso/head silhouette profile split into sleek horizontal scan-bars.
      float profW = mix(0.38, 0.16, smoothstep(0.65, 1.0, ghostFrac)) * (1.0 - 0.45 * t);
      float scan = step(0.32, fract(h * 18.0 - t * 14.0));
      float ghost = fill(x - profW) * inGhostY * scan * (1.0 - smoothstep(0.15, 0.92, t)) * 0.92;

      alpha = max(beam, ghost);
      white = clamp(coreBeam * 0.95 + ghost * 0.55, 0.0, 1.0);
    } else {
      // Arrival on base re-entry pad: downward drop beam widening cleanly at feet and dissolving.
      float t = val;
      float e = 1.0 - (1.0 - t) * (1.0 - t);
      float beamW = mix(0.62, 0.12, e) * mix(1.25, 0.45, h);
      float bands = step(0.28, fract(h * 8.0 + t * 5.5));
      float beam = fill(x - beamW) * mix(0.45, 1.0, bands) * (1.0 - smoothstep(0.60, 1.0, h)) * (1.0 - t * t);
      float core = fill(x - beamW * 0.32) * (1.0 - t) * (1.0 - smoothstep(0.55, 1.0, h));
      alpha = max(beam * 0.82, core);
      white = clamp(core * 0.88, 0.0, 1.0);
    }

    col = mix(col, vec3(1.0), white);
    alpha *= vColor.a;
    if (alpha < 0.004) discard;
    gl_FragColor = vec4(col, alpha);
    #include <colorspace_fragment>
  }
`;
