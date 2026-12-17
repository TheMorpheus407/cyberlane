// The same coverage function draws the ground boundary and the part crossing a fallen body.
export const WARNING_CIRCLE = /* glsl */ `
  if (warn && kind == 2 && prog >= 0.0 && flash == 0.0) {
    float radius = vDim.x;
    float dist = length(p);
    float boundary = dist - radius;
    float pixel = max(length(vec2(dFdx(boundary), dFdy(boundary))), 1e-4);
    float rimAlpha = stroke(boundary, 1.0, pixel);
    vec3 team = vCol.rgb;
    vec3 edgeInk = mix(team, vec3(1.0), 0.39);
    vec4 result = vec4(0.0);
    #ifndef FALLEN_RIM
      float lit = 0.0;
      float pattern = look < 0.5 ? patKinetic(vWorld, px, t)
        : look < 1.5 ? patTech(vWorld, px, t, lit)
        : look < 2.5 ? patOverride(vWorld, t) : patNone(vWorld, px);
      float front = dist - radius * prog;
      float fillAlpha = 0.065 + 0.025 * inside(front, pixel) + 0.03 * pattern;
      over(result, team, vCol.a * fillAlpha * inside(boundary, pixel));
      over(result, team, vCol.a * 0.48 * stroke(front, 0.65, pixel) * inside(boundary, pixel));
      over(result, vec3(0.018, 0.022, 0.029), 0.75 * stroke(boundary, 2.15, pixel));
    #endif
    over(result, edgeInk, rimAlpha);
    result *= min(1.0, 1.5 * vCol.a);
    if (result.a < 0.004) discard;
    gl_FragColor = vec4(result.rgb / result.a, result.a);
    #include <colorspace_fragment>
    return;
  }
`;
