import * as THREE from "three";
import type { RoadPrint } from "./enamelPlan.ts";
import { FOG_GLSL, worldUniforms } from "./shaderCommon.ts";
import { CEL_SHADOW_GLSL, celShadowUniforms } from "../render/celShadow.ts";
import { toonLight } from "../toon.ts";

/** Read the small exchange wordmark directly from the artist's atlas at closest zoom, with crisp golden glow. */
export function exchangePaint(marks: RoadPrint[]) {
  const signs = marks.filter(m => m.motif === "exchange");
  const stock = new THREE.TextureLoader().load(new URL("../../../../../art/world/gen/enamel/paint.webp", import.meta.url).href);
  stock.colorSpace = THREE.SRGBColorSpace;
  stock.flipY = false;
  stock.anisotropy = 4;
  const geo = new THREE.PlaneGeometry(1, 1).rotateX(-Math.PI / 2);
  const mat = new THREE.ShaderMaterial({
    defines: { GROUND_FOG: 1 },
    transparent: true,
    depthWrite: false,
    uniforms: { art: { value: stock }, fogMap: worldUniforms.fogMap, mapSize: worldUniforms.mapSize, lightDir: toonLight.dir, ...celShadowUniforms },
    vertexShader: `varying vec2 panel; varying vec3 world;
      void main(){ world=(instanceMatrix*vec4(position,1.)).xyz; panel=vec2(uv.x,1.-uv.y);
        gl_Position=projectionMatrix*viewMatrix*vec4(world,1.); }`,
    fragmentShader: `uniform sampler2D art; varying vec2 panel; varying vec3 world;
      ${FOG_GLSL}
      uniform vec3 lightDir;
      ${CEL_SHADOW_GLSL}
      void main(){
        vec4 ink = texture2D(art, (vec2(1026., 514.) + 508. * panel) / vec2(1536., 1024.));
        // Lift the gold diamond border and CREDENCE lettering subtly into luminous warm gold while keeping the emerald bed rich,
        // and preserve warm gold visibility across base fog edges so walking around the Core never snaps CREDENCE on/off.
        float goldMask = smoothstep(0.18, 0.48, (ink.r + ink.g) * 0.5 - ink.b * 0.85);
        vec3 base = celShadowTone(ink.rgb * mix(0.68, 1.38, goldMask), celShadow(world, vec3(0.0, 1.0, 0.0), lightDir));
        base += vec3(0.36, 0.28, 0.06) * goldMask;
        vec3 lit = mix(applyFog(base, world.xz), base, 0.62 * goldMask + 0.18);
        gl_FragColor = vec4(lit, ink.a * 0.94);
        #include <colorspace_fragment>
      }`,
  });
  const mesh = new THREE.InstancedMesh(geo, mat, signs.length);
  signs.forEach((s, i) => mesh.setMatrixAt(i, new THREE.Matrix4().makeScale(s.width, 1, s.depth).setPosition(s.x, .012, s.y)));
  mesh.renderOrder = -2;
  return { mesh, dispose() { mesh.dispose(); geo.dispose(); mat.dispose(); stock.dispose(); } };
}
