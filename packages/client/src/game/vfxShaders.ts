export const VERT = /* glsl */ `
  attribute vec3 aPos;
  attribute vec3 aAxisX;
  attribute vec3 aAxisY;
  attribute vec4 aColor;
  attribute vec4 aParams; // shape, t, seed, extra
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

export const FRAG = /* glsl */ `
  varying vec2 vP;
  varying vec4 vColor;
  varying vec4 vParams;
  const float TAU = 6.2831853;
  float fill(float d) { return 1.0 - smoothstep(0.0, max(fwidth(d) * 1.5, 1e-4), d); }
  float hash(float n) { return fract(sin(n * 91.345 + 7.13) * 4375.85); }
  void main() {
    vec2 p = vP;
    int shape = int(vParams.x + 0.5);
    float t = clamp(vParams.y, 0.0, 1.0);
    float seed = vParams.z;
    float extra = vParams.w;
    float e = 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
    float r = length(p);
    float a = atan(p.y, p.x);
    float alpha = 0.0;
    vec3 col = vColor.rgb;
    if (shape == 0) {
      float R = mix(extra, 0.95, e);
      float w = mix(0.11, 0.012, t);
      alpha = fill(abs(r - R) - w) * (1.0 - t * t);
    } else if (shape == 1) {
      float n = max(extra, 3.0);
      float s = abs(fract(a / TAU * n + seed) - 0.5) * 2.0;
      float reach = mix(1.0, 0.3, t) * pow(1.0 - s, 2.6) + 0.2 * (1.0 - t);
      alpha = fill(r - reach) * (1.0 - t * t);
      col = mix(col, vec3(1.0), fill(r - reach * 0.42));
    } else if (shape == 2) {
      float n = max(extra, 4.0);
      float k = floor(a / TAU * n + seed);
      float da = (fract(a / TAU * n + seed) - 0.5) * TAU / n;
      float len = mix(0.34, 0.06, t) * (0.6 + 0.8 * hash(k + seed * 13.0));
      float r0 = mix(0.16, 0.78, e) * (0.75 + 0.5 * hash(k * 3.1 + seed));
      float d = max(abs(r - r0 - len * 0.5) - len * 0.5, abs(da) * r - 0.035);
      alpha = fill(d) * (1.0 - t * t);
    } else if (shape == 3) {
      vec2 q = abs(p);
      float h = max(q.x * 0.866 + q.y * 0.5, q.y);
      float R = mix(extra, 0.9, e);
      float w = mix(0.1, 0.012, t);
      alpha = max(fill(abs(h - R) - w), 0.22 * (1.0 - t) * fill(h - R)) * (1.0 - t * t);
    } else if (shape == 4) {
      for (int i = 0; i < 3; i++) {
        float fi = float(i);
        float R = mix(0.2, 0.42 + 0.26 * fi, e);
        float dir = mod(fi, 2.0) < 0.5 ? 1.0 : -1.0;
        float gate = step(0.42, fract(a / TAU * (2.0 + fi) + seed + fi * 0.37 + t * dir * 0.9));
        alpha = max(alpha, fill(abs(r - R) - mix(0.07, 0.012, t)) * gate);
      }
      alpha *= 1.0 - t * t;
    } else if (shape == 5) {
      for (int i = 0; i < 2; i++) {
        float x0 = mix(-0.55, 0.45, e) - 0.42 * float(i);
        float d = abs((p.x - x0) + abs(p.y) * 0.85) - mix(0.1, 0.03, t);
        d = max(d, abs(p.y) - 0.72);
        alpha = max(alpha, fill(d) * (1.0 - 0.45 * float(i)));
      }
      alpha *= 1.0 - t * t;
    } else if (shape == 6) {
      float along = (p.x + 1.0) * 0.5;
      float halfW = mix(0.08, 1.0, along * along);
      alpha = fill(abs(p.y) - halfW) * along * along;
      col = mix(col, vec3(1.0), fill(abs(p.y) - halfW * 0.38) * step(0.45, along));
    } else if (shape == 7) {
      float up = (p.y + 1.0) * 0.5;
      float halfW = mix(0.75, 0.22, t) * mix(1.0, 0.55, up);
      float bands = step(0.34, fract(up * 7.0 + seed - t * 5.0 * extra));
      alpha = fill(abs(p.x) - halfW) * bands * (1.0 - smoothstep(0.55, 1.0, up)) * (1.0 - t * t);
      col = mix(col, vec3(1.0), 0.5 * fill(abs(p.x) - halfW * 0.3));
    } else if (shape == 8) {
      float h = abs(p.x) + abs(p.y);
      alpha = max(fill(abs(h - 0.78) - 0.09), extra * fill(h - 0.36)) * (1.0 - t * t);
    } else if (shape == 10) {
      // The rear prongs fold into the bore while the bright wedge snaps out along the barrel.
      p.x = (p.x + 0.8) / (1.0 - t * 0.55) - 0.8;
      float flank = abs(p.y + 0.07 * p.x);
      float spear = min((p.x + 0.94) * 1.65, (0.98 - p.x) * 0.40) - flank;
      float slit = flank - (0.39 + p.x * 0.70);
      float wing = min((p.x + 0.89) * 2.2, (-0.18 - p.x) * 0.70) - abs(flank + p.x * 0.77);
      float edge = max(min(spear, -slit), wing);
      alpha = fill(-edge) * (1.0 - smoothstep(0.72, 1.0, t));
      col = mix(col * 0.12, col, step(0.050, edge));
      col = mix(col, vec3(1.0), step(0.12, spear) * step(-0.03, p.y));
    } else if (shape == 11) {
      // Sheared flakes disperse beyond the contact. The open spaces expose the target through the spray.
      float spread = mix(0.12, 0.91, e);
      float edge = -2.0;
      for (int i = 0; i < 5; i++) {
        float k = float(i) - 2.0;
        vec2 dir = normalize(vec2(1.0, k * 0.64));
        vec2 q = p - vec2(-0.74, 0.0) - dir * spread * (1.28 - abs(k)*0.10);
        float u = dot(q, dir);
        float v = dot(q, vec2(-dir.y, dir.x));
        float width = min((u + 0.26) * 0.52, (0.33 - u) * 0.31);
        edge = max(edge, width * (1.0 - 0.45*t) - abs(v));
      }
      // A short crease on the entry side keeps contact visible beside an opaque hull.
      float crease = abs(p.x + 0.70 - 0.54 * abs(p.y)) - mix(0.115, 0.015, e);
      edge = max(edge, min(-crease, (1.0 - t) * 0.58 - abs(p.y)));
      alpha = fill(-edge) * (1.0 - smoothstep(0.63, 1.0, t));
      col = mix(col * 0.30, col, step(0.013, edge));
      col = mix(col, vec3(1.0), step(0.051, edge));
    } else if (shape == 12) {
      // Bevelled chips open away from the shoulder; the face stays clear in the middle.
      float edge = -1.0;
      float face = 0.0;
      for (int i = 0; i < 3; i++) {
        vec2 dir = i == 0 ? vec2(0.77, 0.64) : i == 1 ? vec2(-0.94, 0.34) : vec2(0.95, -0.31);
        vec2 q = p - dir * (0.22 + e * (i == 2 ? 0.29 : 0.57));
        q.y += 0.62 * t * t + (i == 2 ? 0.18 : 0.0);
        float u = dot(q, dir);
        float v = dot(q, vec2(-dir.y, dir.x));
        float scale = 1.0 - 0.68 * t;
        float bevel = min((i == 0 ? 0.24 : 0.16) * scale - abs(u), 0.085 * scale - abs(v - u * 0.39));
        bevel = min(bevel, 0.18 * scale - u - 1.4 * v);
        if (bevel > edge) { edge = bevel; face = v; }
      }
      alpha = fill(-edge) * (1.0 - smoothstep(0.61, 1.0, t));
      col = mix(col * 0.10, mix(col, vec3(0.95), 0.42 * step(0.012, face)), step(0.016, edge));
    } else if (shape == 14) {
      float heat = exp(-6.0*r*r);
      alpha = heat * (0.45 + 0.55*extra);
      col = mix(col, vec3(1.0), heat * extra);
    } else if (shape == 16) {
      float lobes = 0.07 * sin(a * 5.0 + seed * TAU) + 0.04 * sin(a * 9.0);
      alpha = (1.0 - smoothstep(0.35, 0.92, r + lobes)) * sin(3.14159 * t);
    } else if (shape == 17) {
      alpha = exp(-5.0*r*r) * (1.0-smoothstep(0.6,1.0,r)) * (1.0-t)*(1.0-t);
    } else if (shape == 18) {
      float front = 0.18 + 0.65*t;
      float dust = abs(r-front+0.028*sin(a*7.0+seed));
      alpha = exp(-48.0*dust*dust) * (1.0-smoothstep(0.64,1.0,r)) * (1.0-t)*(1.0-t);
    } else {
      alpha = fill(r - mix(0.95, 0.15, t)) * (1.0 - t);
      col = mix(col, vec3(1.0), 0.6);
    }
    alpha *= vColor.a;
    if (alpha < 0.004) discard;
    gl_FragColor = vec4(col, alpha);
    #include <colorspace_fragment>
  }
`;
