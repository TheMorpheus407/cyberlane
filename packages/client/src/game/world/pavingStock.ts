/** Each edge of the triangular lattice shares its two samples with the neighbouring patch. */
export const LANE_STOCK = /* glsl */ `
  #ifdef LANE_SURFACE
    vec4 asphaltPatch(vec2 uv, vec2 site, vec2 dx, vec2 dy) {
      vec3 h = fract(site.xyx * vec3(0.1031,0.1030,0.0973));
      h += dot(h,h.yzx+33.33);
      vec3 rnd = fract((h.xxy+h.yzz)*h.zyx);
      float angle = 6.2831853*rnd.x;
      mat2 turn = mat2(cos(angle),sin(angle),-sin(angle),cos(angle));
      return textureGrad(surfaceMap,turn*uv+rnd.yz,turn*dx,turn*dy);
    }
    vec4 asphalt(vec2 metres) {
      vec2 uv = metres/10.8;
      vec2 lattice = mat2(1.0,0.0,-0.57735,1.15470)*metres/6.1;
      vec2 cell = floor(lattice), f = fract(lattice);
      bool upper = f.x+f.y>1.0;
      vec2 origin = cell + (upper ? vec2(1.0) : vec2(0.0));
      vec3 weight = vec3(abs(1.0-f.x-f.y), upper ? 1.0-f.y : f.x, upper ? 1.0-f.x : f.y);
      weight *= weight;
      weight /= dot(weight,vec3(1.0));
      vec2 dx = dFdx(uv), dy = dFdy(uv);
      return weight.x*asphaltPatch(uv,origin,dx,dy)
        + weight.y*asphaltPatch(uv,cell+vec2(1,0),dx,dy)
        + weight.z*asphaltPatch(uv,cell+vec2(0,1),dx,dy);
    }
  #endif
`;

// Base plaza design: generated wet emerald-teal concourse apron with double brass expansion joints and warm golden
// edge sheen, warm amber-accented arrival dock rings (berth.webp), and a calm circular Core platform track.
export const STREET_STOCK = /* glsl */ `
      #ifdef EXCHANGE_FLOOR
        float d0 = distance(vW.xz, courts[0].xy);
        float d1 = distance(vW.xz, courts[1].xy);
        bool isTeamA = d0 < d1;
        vec3 court = isTeamA ? courts[0] : courts[1];
        vec2 relCourt = vW.xz - court.xy;
        float rCourt = length(relCourt);

        // Designed teal wet-stone arrival bay with inlaid double brass perimeter joints & corner drains (exchange-court.webp),
        // sized and shifted so the brass frame cleanly encloses CREDENCE, all five spawn pads (01..05), and DISTRICT/BACKSTREET
        // CORE on both maps, while masking tightly at the outer lip of the brass rail to exclude the baked blue outer margin
        // (eliminating the ruler-straight vertical wet-specular clip seam east of the brass border).
        vec2 bayCenter = vec2(court.x + (isTeamA ? -5.5 : 5.5), court.y - 0.2);
        vec2 baySize = vec2(court.z * 1.44, court.z * 1.54);
        vec2 plazaUv = (vW.xz - bayCenter) / baySize + 0.5;
        vec3 bayTex = texture2D(plazaMap, clamp(vec2(plazaUv.x, 1.0 - plazaUv.y), 0.002, 0.998)).rgb;
        float inX = smoothstep(0.068, 0.074, plazaUv.x) * (1.0 - smoothstep(0.924, 0.930, plazaUv.x));
        float inY = smoothstep(0.049, 0.055, plazaUv.y) * (1.0 - smoothstep(0.910, 0.916, plazaUv.y));
        float bayMask = inX * inY;
        // Preserve full teal stone colour, brushed gold joints, and warm perimeter sheen over wet midnight outer pavers.
        stock = mix(stock * vec3(1.06, 1.09, 1.14), bayTex * vec3(1.52, 1.58, 1.62), bayMask);

        // Warm amber-accented arrival dock rings (berth.webp): crisp brushed steel, orange chevrons, and lit corner lamps,
        // restored to full colour richness while staying cleanly subordinate to Operative pink/lime selection rings.
        vec2 landing = vW.xz - berths[0];
        for (int i = 1; i < BERTH_COUNT; i++) {
          vec2 delta = vW.xz - berths[i];
          if (dot(delta, delta) < dot(landing, landing)) landing = delta;
        }
        float rPad = length(landing);
        if (rPad < 1.58) {
          vec3 hardware = texture2D(berthMap, clamp(landing * vec2(1.0, -1.0) / 3.05 + 0.5, 0.002, 0.998)).rgb;
          float padMask = 1.0 - smoothstep(1.44, 1.54, rPad);
          float amberTrim = smoothstep(0.14, 0.42, hardware.r - hardware.b);
          vec3 richPad = hardware * 1.72 + vec3(0.28, 0.15, 0.02) * amberTrim;
          stock = mix(stock, richPad, padMask);
        }

        // Sleek circular Core platform zone: subtle darkened bezel inside the Core's calm tech ring.
        float innerCore = 1.0 - smoothstep(5.45, 5.85, rCourt);
        stock = mix(stock, stock * vec3(0.84, 0.89, 0.96), innerCore * 0.32);
      #endif
`;
