/** Keep the source atlas positions of rivets, recesses and lamp lenses on every return. */
export const EDGE_NORMALS = /* glsl */ `
  #ifdef EDGE_NORMAL
    uniform sampler2D edgeNormal;
    vec3 edgeDirection(vec3 n) {
      vec3 qx=dFdx(vW), qy=dFdy(vW);
      vec2 tx=dFdx(vUv), ty=dFdy(vUv);
      vec3 bx=cross(qy,n), by=cross(n,qx);
      vec3 s=bx*tx.x+by*ty.x, t=bx*tx.y+by*ty.y;
      float magnitude=max(dot(s,s),dot(t,t));
      vec3 normal=texture2D(edgeNormal,vUv).xyz*2.0-1.0;
      return normalize(n*normal.z+(s*normal.x+t*normal.y)*0.72*inversesqrt(max(magnitude,1e-10)));
    }
  #endif
`;

export const EDGE_LIGHT = /* glsl */ `
  #ifdef EDGE_PBR
    vec3 orm=texture2D(edgeStock,vUv).rgb;
    float sky=max(0.0,n.y);
    vec3 bounce=texture2D(reflections,vW.xz/mapSize).rgb;
    // Wet stone is dark: the castings of curbs and banks carry the colour of the light beside them, not their own grey.
    float footAO = mix(0.52, 0.86, smoothstep(0.04, 0.34, vW.y));
    float paleCap = smoothstep(0.28, 0.62, dot(col, vec3(0.333)));
    col *= mix(0.34, 0.12, paleCap) * footAO;
    float sheen=(0.18+0.36*orm.b)*(1.0-orm.g*0.84)*(0.24+0.76*sky);
    vec3 warmBounce = bounce / (vec3(1.0) + bounce * 0.48);
    // The light keeps its colour on the stone (a grey lift reads as dry concrete) and lies on it as a sheen that
    // follows the casting's own roughness, with only a little of it as an even wash.
    float bounceGrey = dot(warmBounce, vec3(0.3, 0.5, 0.2));
    warmBounce = max(mix(vec3(bounceGrey), warmBounce, 1.7), vec3(0.0));
    col=col*(0.74+0.26*orm.r)+sheen*(vec3(0.008,0.015,0.030)+1.25*warmBounce);
    col+=warmBounce*(0.02 + 0.04*sky)*(0.55 + 0.45*orm.r);
  #endif
  float wallLedHit = 0.0;
  #ifdef RAIL
    if (vFixture.r>0.5) {
      vec3 lens=texture2D(baseMap,vUv).rgb;
      float amber=smoothstep(0.018,0.13,lens.r-lens.g)*smoothstep(0.008,0.05,lens.g-lens.b);
      wallLedHit = amber;
      col+=mix(vec3(1.45,0.72,0.20),vec3(0.24,0.88,1.55),vFixture.g)*amber*1.25;
    }
  #endif
`;
