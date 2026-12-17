import * as THREE from "three";
import { alphabet, glyphAdvance, spaceAdvance, textWidth, type Inscription } from "./enamelPlan.ts";
import { FOG_GLSL, worldUniforms } from "./shaderCommon.ts";

/** The native glyph texture keeps the narrow stencil cuts legible at the closest zoom. */
export function roadLettering(labels: readonly Inscription[]) {
  const positions:number[]=[], coords:number[]=[], weights:number[]=[], indices:number[]=[];
  for (const p of labels) {
    const c=Math.cos(p.angle),s=Math.sin(p.angle),step=p.size*glyphAdvance,sp=p.size*spaceAdvance;
    let cursor = -textWidth(p.text, p.size) / 2;
    for (const ch of [...p.text]) {
      const adv = ch === " " ? sp : step;
      const slot=alphabet.indexOf(ch);
      if (slot>=0) {
        const centre=cursor+adv/2;
        const base=positions.length/3;
        for (const [u,v] of [[0,0],[1,0],[1,1],[0,1]]) {
          const x=centre+(u-.5)*step, y=(v-.5)*p.size;
          positions.push(p.x+c*x-s*y,.015,p.y+s*x+c*y);
          coords.push(((slot%8)+u)/8,(Math.floor(slot/8)+v)*96/512);
          weights.push(p.opacity);
        }
        indices.push(base,base+2,base+1,base,base+3,base+2);
      }
      cursor += adv;
    }
  }
  const geo=new THREE.BufferGeometry();
  geo.setAttribute("position",new THREE.Float32BufferAttribute(positions,3));
  geo.setAttribute("uv",new THREE.Float32BufferAttribute(coords,2));
  geo.setAttribute("opacity",new THREE.Float32BufferAttribute(weights,1));
  geo.setIndex(indices);
  const atlas=new THREE.TextureLoader().load(new URL("../../../../../art/world/gen/enamel/type.webp",import.meta.url).href);
  atlas.flipY=false;
  atlas.anisotropy=4;
  const mat=new THREE.ShaderMaterial({
    defines:{GROUND_FOG:1}, uniforms:{atlas:{value:atlas},fogMap:worldUniforms.fogMap,mapSize:worldUniforms.mapSize},
    vertexShader:`attribute float opacity; varying vec2 texel,world; varying float strength;
      void main(){texel=uv;world=position.xz;strength=opacity;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader:`uniform sampler2D atlas; varying vec2 texel,world; varying float strength;
      ${FOG_GLSL}
      void main(){gl_FragColor=vec4(applyFog(vec3(.47,.50,.50),world),texture2D(atlas,texel).a*strength);
      #include <colorspace_fragment>
      }`,transparent:true,depthWrite:false
  });
  const mesh=new THREE.Mesh(geo,mat);
  mesh.renderOrder=-2;
  return {mesh,dispose(){geo.dispose();mat.dispose();atlas.dispose();}};
}
