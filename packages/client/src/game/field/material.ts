import * as THREE from "three";
import { FACTION_ENAMEL } from "./enamel.ts";
import { TEAM_COLOR } from "../colors.ts";
import { TOON_PARS, toonUniforms } from "../world/shaderCommon.ts";
import type { FieldKind } from "./objects.ts";

export function fieldMaterial(kind: FieldKind, team: keyof typeof TEAM_COLOR, map: THREE.Texture, mask: THREE.Texture,
                              clock: { value: number }): THREE.ShaderMaterial {
  const defines: Record<string, number> = {};
  if (kind === "decoy") defines.DECOY = 1;
  else if (kind === "clone") defines.CLONE = 1;
  else if (kind === "brush") defines.BRUSH = 1;
  else if (kind === "trap") defines.TRAP = 1;
  else if (kind === "pickup") defines.PICKUP = 1;
  else if (kind === "ward") defines.WARD = 1;

  return new THREE.ShaderMaterial({
    side: THREE.DoubleSide,
    transparent: kind === "decoy" || kind === "clone",
    depthWrite: kind !== "decoy",
    defines,
    uniforms: { ...toonUniforms(), map: { value: map }, ledMap: { value: mask }, team: { value: new THREE.Color(TEAM_COLOR[team]) }, clock },
    vertexShader: `
      #include <common>
      #include <skinning_pars_vertex>
      uniform float clock;
      varying vec2 tex;
      varying vec3 n;
      varying vec3 vWorld;
      varying float height;
      void main() {
        tex=uv;
        #include <beginnormal_vertex>
        #include <skinbase_vertex>
        #include <skinnormal_vertex>
        #include <begin_vertex>
        #include <skinning_vertex>
        height=transformed.y;
        mat4 pose=modelMatrix;
        #ifdef USE_INSTANCING
          pose*=instanceMatrix;
        #endif
        vec4 wp=pose*vec4(transformed,1.0);
        #ifdef BRUSH
          float sway=sin(clock*2.2+wp.x*1.4+wp.z*1.1)*0.075+cos(clock*1.5-wp.z*1.7)*0.04;
          float lift=clamp(transformed.y,0.0,1.5);
          wp.x+=sway*lift;
          wp.z+=sway*0.6*lift;
        #endif
        vWorld=wp.xyz;
        n=normalize(transpose(inverse(mat3(pose)))*objectNormal);
        gl_Position=projectionMatrix*viewMatrix*wp;
      }`,
    fragmentShader: `
      ${TOON_PARS}
      ${FACTION_ENAMEL}
      uniform sampler2D map, ledMap;
      uniform vec3 team;
      uniform float clock;
      varying vec2 tex;
      varying vec3 n;
      varying vec3 vWorld;
      varying float height;
      void main(){
        vec3 raw=texture2D(map,tex).rgb;
        vec3 base=toonShade(raw,n);
        float led=smoothstep(0.18,0.68,texture2D(ledMap,tex).r);
        vec3 enamel=factionEnamel(team,raw.r,n);
        float pulse=1.0;
        #ifdef TRAP
          pulse=0.45+0.55*(0.5+0.5*sin(clock*5.2));
        #endif
        #ifdef PICKUP
          pulse=0.82+0.30*(0.5+0.5*sin(clock*4.0));
        #endif
        #ifdef WARD
          pulse=0.72+0.36*(0.5+0.5*sin(clock*3.4));
        #endif
        vec3 c=mix(base,enamel*pulse,led);
        float alpha=1.0;
        #ifdef CLONE
          vec3 vd=normalize(cameraPosition-vWorld);
          float fr=pow(max(1.0-abs(dot(normalize(n),vd)),1e-4),2.1);
          float wave=smoothstep(0.80,0.96,fract(height*1.4-clock*0.7));
          c=mix(c,team*1.15,0.16+0.36*fr+0.12*wave)+team*(0.30*fr);
          alpha=mix(0.80,0.96,fr);
        #endif
        #ifdef DECOY
          vec3 vd=normalize(cameraPosition-vWorld);
          float fr=pow(max(1.0-abs(dot(normalize(n),vd)),1e-4),2.0);
          float scan=smoothstep(0.62,0.90,fract(height*12.0-clock*2.2));
          c=mix(c*0.76,team*1.22,0.30+0.44*fr+0.24*scan)+team*(0.46*fr+0.22*scan);
          alpha=mix(0.50,0.90,fr)*(0.86+0.14*scan);
        #endif
        gl_FragColor=vec4(c,alpha);
        #include <colorspace_fragment>
      }`,
  });
}
