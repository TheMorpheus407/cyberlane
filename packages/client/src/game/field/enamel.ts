import type * as THREE from "three";
import { CORE_CUTAWAY } from "../vfxCoreShader.ts";
import { FOG_GLSL, HOLE_PARS, TOON_PARS } from "../world/shaderCommon.ts";
import { createStructMaterial, createUnitMaterial } from "../worldShaders.ts";

/** The faction paint keeps the planes of the ceramic around it, with emission in the highlights. */
export const FACTION_ENAMEL = `
  vec3 factionEnamel(vec3 tint, float paint, vec3 n) {
    float value=mix(0.28,1.13,smoothstep(0.12,0.66,paint));
    vec3 dyed=mix(tint,vec3(1.),0.12*smoothstep(0.46,0.72,paint))*value;
    return mix(toonShade(dyed,n),dyed,0.29)+tint*0.08*step(0.56,paint);
  }`;

export function structureEnamel(base: THREE.Texture, led: THREE.Texture, team: THREE.Color, core=false) {
  const material=createStructMaterial(base,led,team,core);
  material.fragmentShader=`
    uniform sampler2D baseMap,ledMap;
    uniform vec3 teamColor;
    uniform float level,ledPower,seqPower,corePower;
    varying vec2 vUv;
    varying vec3 vNormalW,vW;
    varying float vDepth;
    ${FOG_GLSL}
    ${TOON_PARS}
    ${HOLE_PARS}
    ${CORE_CUTAWAY}
    ${FACTION_ENAMEL}
    void main(){
      vec2 cut=structureCutaway(vDepth);
      vec3 base=texture2D(baseMap,vUv).rgb;
      vec3 mask=texture2D(ledMap,vUv).rgb;
      vec3 ceramic=toonShade(base,vNormalW);
      float sequence=smoothstep(0.25,0.60,mask.g);
      float lamp=smoothstep(0.62,0.8,mask.r);
      float heart=smoothstep(0.2,0.4,mask.r)*(1.0-lamp);
      vec3 enamel=factionEnamel(teamColor,base.r,vNormalW);
      float power=lamp*ledPower+heart*(0.45*ledPower+0.55*corePower)+sequence*seqPower*step(mask.b,level+0.002);
      vec3 col=mix(ceramic,mix(vec3(0.064,0.045,0.061),enamel,clamp(power,0.,1.)),max(sequence,max(lamp,heart)));
      gl_FragColor=vec4(applyFog(cutawayEdge(cutawayPlate(col,cut.x),cut.y),vW.xz),1.);
      #include <colorspace_fragment>
    }`;
  return material;
}

export function unitEnamel(base: THREE.Texture,led: THREE.Texture,bones: THREE.Texture) {
  const material=createUnitMaterial(base,led,bones);
  material.fragmentShader=`
    uniform sampler2D baseMap,ledMap;
    varying vec2 vUv;
    varying vec3 vNormalW,vTeam;
    varying float vLed;
    varying vec4 vFlash;
    ${TOON_PARS}
    ${FACTION_ENAMEL}
    void main(){
      vec3 base=texture2D(baseMap,vUv).rgb;
      vec3 shell=toonShade(base,vNormalW);
      float mask=smoothstep(0.25,0.6,texture2D(ledMap,vUv).r);
      vec3 color=mix(shell,mix(vec3(.064,.045,.061),factionEnamel(vTeam,base.r,vNormalW),vLed),mask);
      float rim=1.0-smoothstep(0.08,0.35,abs((viewMatrix*vec4(normalize(vNormalW),0.0)).z));
      gl_FragColor=vec4(mix(color,vFlash.rgb,vFlash.a*rim),1.);
      #include <colorspace_fragment>
    }`;
  return material;
}
