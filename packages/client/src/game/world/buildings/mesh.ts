import * as THREE from "three";
import type { GLTF } from "three/examples/jsm/loaders/GLTFLoader.js";
import { mergeGeometries } from "three/examples/jsm/utils/BufferGeometryUtils.js";
import { coreUniforms } from "../../vfxCoreOcclusion.ts";
import { CORE_CUTAWAY } from "../../vfxCoreShader.ts";
import { OPTICS_LAYER, opticsUniforms } from "../../render/streetOptics.ts";
import { combatLightUniforms } from "../../render/combatLights.ts";
import { FOG_GLSL, HOLE_PARS, TOON_PARS, toonUniforms, worldUniforms } from "../shaderCommon.ts";
import { MATERIAL_PARS, materialUniforms } from "../materialLayer.ts";
import { CEL_SHADOW_GLSL, celShadowUniforms } from "../../render/celShadow.ts";
import type { StreetVolume } from "../shopPlan.ts";

function streetLight(material: THREE.Material): void {
  // Keep foreground buildings and tall roofs 100% solid & architectural so 3D depth reads unambiguously,
  // rendering occluded Operatives via crisp team-tinted rimmed X-ray silhouettes (applyStructureXray).
  material.transparent = false;
  material.depthWrite = true;
  material.onBeforeCompile = shader => {
    Object.assign(shader.uniforms, worldUniforms, coreUniforms, opticsUniforms, combatLightUniforms, toonUniforms(), materialUniforms, celShadowUniforms);
    shader.vertexShader = shader.vertexShader.replace("#include <common>", `#include <common>
      attribute float windowPower;
      varying float emissionPower;
      varying vec3 buildingWorld;
      varying vec3 buildingNormalW;`).replace("#include <project_vertex>", `#include <project_vertex>
      // The warm-pixel bake also finds copper roofs. Their upward slopes take the sky light.
      emissionPower = windowPower * (1.0 - 0.96 * smoothstep(0.42, 0.80, normal.y));
      buildingWorld = (modelMatrix * instanceMatrix * vec4(transformed,1.0)).xyz;
      buildingNormalW = normalize(mat3(modelMatrix * instanceMatrix) * normal);`);
    shader.fragmentShader = shader.fragmentShader.replace("#include <common>", `#include <common>
      #define CORE_CUTAWAY 1
      uniform mat4 eyeViewProj;
      uniform float uTime;
      varying float emissionPower;
      varying vec3 buildingWorld;
      varying vec3 buildingNormalW;
      ${FOG_GLSL}
      ${TOON_PARS}
      ${MATERIAL_PARS}
      ${CEL_SHADOW_GLSL}
      ${HOLE_PARS}
      ${CORE_CUTAWAY}`).replace("#include <emissivemap_fragment>", `#include <emissivemap_fragment>
      totalEmissiveRadiance *= emissionPower;`).replace("#include <opaque_fragment>", `
      if (cameraPosition.y<0.0 && buildingWorld.y<0.0) discard;
      // Separate glowing storefront interiors & signage into rich HDR radiance while keeping twilight metal grounded.
      vec3 em = totalEmissiveRadiance;
      float emLuma = max(em.r, max(em.g, em.b));
      // Strip accidental magenta-pink from architecture glass/sign emissives (magenta stays reserved for Team A).
      float magEm = smoothstep(0.14, 0.36, min(em.r, em.b) - em.g * 1.15);
      em = mix(em, vec3(0.28, 0.78, 1.0) * emLuma, magEm * 0.90);
      float isCoolSign = smoothstep(0.02, 0.20, em.b - em.r * 0.85) * smoothstep(0.08, 0.35, em.g);
      float isWarmGlass = smoothstep(0.03, 0.20, em.r - em.b * 0.92);
      // Warm storefront interior depth shimmer (subtle animated lantern/interior warmth & glass parallax sheen)
      vec3 nW = normalize(buildingNormalW);
      vec3 vW = normalize(cameraPosition - buildingWorld);
      float fresGlass = pow(max(1.0 - abs(dot(nW, vW)), 0.0), 2.2);
      float warmPulse = 0.96 + 0.04 * sin(uTime * 1.4 + buildingWorld.x * 0.55 + buildingWorld.z * 0.35);
      float floorLift = mix(1.22, 0.94, smoothstep(1.2, 5.2, buildingWorld.y));
      vec3 warmBoost = em * vec3(1.28, 0.94, 0.56) * 2.95 * warmPulse * floorLift;
      vec3 cyanBoost = em * vec3(0.54, 1.24, 1.54) * 3.15;
      vec3 neutralBoost = em * 2.25;
      vec3 hdrEmissive = mix(mix(neutralBoost, warmBoost, isWarmGlass), cyanBoost, isCoolSign);
      hdrEmissive += vec3(0.24, 0.54, 0.92) * fresGlass * smoothstep(0.14, 0.52, emLuma) * 0.32;
      // Weather oversaturated flat royal-blue & bright mint/teal shed/roof paint (SPOTLESS / OVERVOLT) into gritty twilight slate.
      vec3 bodyLight = outgoingLight - totalEmissiveRadiance;
      float bluePaint = smoothstep(0.06, 0.22, diffuseColor.b - max(diffuseColor.r, diffuseColor.g) * 1.18) * (1.0 - smoothstep(0.05, 0.20, emLuma));
      float mintPaint = smoothstep(0.03, 0.14, diffuseColor.g - diffuseColor.r * 1.12) * smoothstep(0.04, 0.18, diffuseColor.b) * (1.0 - smoothstep(0.05, 0.20, emLuma));
      float roofTint = smoothstep(0.45, 0.78, nW.y) * smoothstep(0.04, 0.16, diffuseColor.g - diffuseColor.r);
      float bodyLuma = dot(bodyLight, vec3(0.2126, 0.7152, 0.0722));
      float grime = mix(0.68, 1.0, smoothstep(0.95, 2.35, buildingWorld.y));
      vec3 weatheredSlate = mix(bodyLight, vec3(bodyLuma) * vec3(0.48, 0.62, 0.88), 0.72) * grime;
      bodyLight = mix(bodyLight, weatheredSlate, max(bluePaint, max(mintPaint * 0.92, roofTint * 0.90)));
      // The key light draws one hard terminator on the architecture, and what stands in its way cuts the same tone.
      float keyFacing = dot(nW, lightDir);
      float keyEdge = max(fwidth(keyFacing) * 0.75, 1e-4);
      float keyLit = smoothstep(th1 - keyEdge, th1 + keyEdge, keyFacing);
      if (keyLit > 0.0) keyLit *= celShadow(buildingWorld, nW, lightDir);
      bodyLight = celShadowTone(bodyLight, mix(1.0, keyLit, celShadowFit.w));
      #ifdef USE_AOMAP
        // Recesses, door frames and undersides take one flat darker tone from the generated occlusion map.
        float recessEdge = max(fwidth(ambientOcclusion), 0.02);
        float recess = 1.0 - smoothstep(0.52 - recessEdge, 0.52 + recessEdge, ambientOcclusion);
        bodyLight *= mix(vec3(1.0), vec3(0.50, 0.54, 0.74), recess * celShadowFit.w);
      #endif
      // Stamped metal, glazing and painted render answer the key light from their generated roughness and metal maps.
      vec3 detailW = normalize((vec4(normal, 0.0) * viewMatrix).xyz);
      bodyLight = materialGloss(bodyLight, Surface(diffuseColor.rgb, roughnessFactor * 0.55, min(metalnessFactor * 3.0, 1.0), 0.0), detailW, vW, vec3(0.0));
      // Crisp architectural ink rim and vertical warm-vs-cool contrast matching the inked Operatives.
      float vertical = 1.0 - smoothstep(0.35, 0.78, abs(nW.y));
      float inkRim = pow(max(1.0 - abs(dot(nW, vW)), 0.0), 3.2) * (1.0 - smoothstep(0.08, 0.30, emLuma));
      vec3 nightFill = diffuseColor.rgb * mix(vec3(0.042, 0.062, 0.114), vec3(0.076, 0.100, 0.160), vertical);
      outgoingLight = (bodyLight * 0.82 + nightFill) * (1.0 - inkRim * 0.44) + hdrEmissive * (0.92 + 0.52 * smoothstep(0.14, 0.72, emLuma));
      // Shop interiors and neon signs remain vivid on the closed side of the vision grid.
      outgoingLight = mix(applyFog(outgoingLight,buildingWorld.xz), outgoingLight, mix(0.72, 0.96, smoothstep(0.08, 0.48, emLuma)));
      float drop = smoothstep(0.0, 9.0, -buildingWorld.y);
      vec3 lowerMist = outgoingLight * vec3(0.42, 0.62, 0.92) + vec3(0.008, 0.018, 0.042) + hdrEmissive * 0.62;
      outgoingLight = mix(outgoingLight, lowerMist, drop * 0.70);
      if (cameraPosition.y < 0.0) {
        // Planar mirror pass: reflect pure luminous storefront interiors & neon signage cleanly across the wet road
        // while keeping unlit dark concrete/ink rims completely dark so zero dark outline artifacts show in puddles.
        vec4 eyeClip = eyeViewProj * vec4(buildingWorld, 1.0);
        float eyeY = eyeClip.y / max(eyeClip.w, 0.001);
        float eyeX = abs(eyeClip.x / max(eyeClip.w, 0.001));
        float inView = smoothstep(4.60, 2.20, eyeY) * smoothstep(1.50, 1.02, eyeX);
        float emitMask = smoothstep(0.06, 0.24, emLuma) * inView;
        outgoingLight = hdrEmissive * 1.12 * emitMask;
        diffuseColor.a = emitMask > 0.08 ? 1.0 : 0.25;
      } else {
        if (buildingWorld.y >= 0.10) outgoingLight = applyStructureXray(outgoingLight, vViewPosition.z);
        diffuseColor.a = 1.0;
      }
      #include <opaque_fragment>`);
  };
}

export interface BuildingSite extends StreetVolume { bottom: number; kind: string }

export class BuildingMesh {
  readonly group = new THREE.Group();
  private readonly parts: THREE.InstancedMesh[] = [];
  private readonly materials = new Set<THREE.Material>();
  private readonly textures = new Set<THREE.Texture>();
  private readonly geometries = new Set<THREE.BufferGeometry>();
  private readonly size = new THREE.Vector3();
  private readonly matrix = new THREE.Object3D();
  private lastSites: BuildingSite[] = [];
  private hasDrawn = false;

  constructor(asset: Pick<GLTF,"scene">, capacity: number, sharedMaterial?: THREE.Material) {
    this.group.matrixAutoUpdate = false;
    this.group.matrixWorldAutoUpdate = false;
    asset.scene.updateMatrixWorld(true);
    const bounds = new THREE.Box3().setFromObject(asset.scene, true);
    const centre = bounds.getCenter(new THREE.Vector3());
    bounds.getSize(this.size);
    const sources = new Set<THREE.BufferGeometry>();
    const shells = new Map<THREE.Material | THREE.Material[],THREE.BufferGeometry[]>();
    let facade: THREE.MeshStandardMaterial | undefined;
    asset.scene.traverse(object => {
      if (!(object instanceof THREE.Mesh)) return;
      const original = object.geometry as THREE.BufferGeometry;
      const geometry = original.clone().applyMatrix4(object.matrixWorld).translate(-centre.x, -bounds.min.y, -centre.z);
      sources.add(original);
      const materials: THREE.Material[] = Array.isArray(object.material) ? object.material : [object.material];
      let batchMaterial: THREE.Material | THREE.Material[] = object.material;
      let power = 1;
      // The architecture bake shares all PBR maps between its shell and its lit inserts.
      // Keep their two light powers on vertices so the renderer can issue one draw for both.
      const surface = object.material;
      if (surface instanceof THREE.MeshStandardMaterial && / (shell|glass and signage)(\.\d+)?$/.test(surface.name)
        && surface.emissive.r === surface.emissive.g && surface.emissive.r === surface.emissive.b
        && (!facade || (surface.map === facade.map && surface.emissiveMap === facade.emissiveMap
          && surface.normalMap === facade.normalMap && surface.roughnessMap === facade.roughnessMap
          && surface.metalnessMap === facade.metalnessMap && surface.aoMap === facade.aoMap
          && surface.color.equals(facade.color) && surface.roughness === facade.roughness && surface.metalness === facade.metalness))) {
        power = surface.emissive.r;
        if (!facade) {
          facade = surface.clone();
          facade.emissive.setRGB(1,1,1);
          this.materials.add(facade);
          streetLight(facade);
        }
        batchMaterial = facade;
      }
      geometry.setAttribute("windowPower",new THREE.Uint8BufferAttribute(new Uint8Array(
        geometry.getAttribute("position").count).fill(Math.round(power*255)),1,true));
      const previous = shells.get(batchMaterial);
      if (previous) previous.push(geometry); else shells.set(batchMaterial,[geometry]);
      for (const material of materials) {
        if (this.materials.has(material)) continue;
        if (material !== sharedMaterial) {
          this.materials.add(material);
          for (const value of Object.values(material)) if (value instanceof THREE.Texture) this.textures.add(value);
        }
        if (material instanceof THREE.MeshStandardMaterial) streetLight(material);
      }
    });
    for (const [material,pieces] of shells) {
      const geometry = pieces.length === 1 ? pieces[0] : mergeGeometries(pieces);
      if (pieces.length > 1) for (const piece of pieces) piece.dispose();
      this.geometries.add(geometry);
      const mesh = new THREE.InstancedMesh(geometry, material, capacity);
      mesh.layers.enable(OPTICS_LAYER);
      mesh.renderOrder = 3.2;
      mesh.count = 0;
      mesh.frustumCulled = false;
      mesh.matrixAutoUpdate = false;
      mesh.matrixWorldAutoUpdate = false;
      mesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
      this.parts.push(mesh);
      this.group.add(mesh);
    }
    for (const original of sources) original.dispose();
  }

  draw(sites: readonly BuildingSite[]): void {
    if (this.hasDrawn && sites.length === this.lastSites.length) {
      let same = true;
      for (let i = 0; i < sites.length; i++) {
        if (sites[i] !== this.lastSites[i]) { same = false; break; }
      }
      if (same) return;
    }
    this.hasDrawn = true;
    this.lastSites.length = sites.length;
    for (let i = 0; i < sites.length; i++) this.lastSites[i] = sites[i];
    sites.forEach((site, index) => {
      const scale = Math.min(site.width / this.size.x, site.depth / this.size.z, site.height / this.size.y);
      this.matrix.scale.setScalar(scale);
      this.matrix.rotation.y = site.yaw;
      this.matrix.position.set(site.x, site.bottom, site.y);
      this.matrix.updateMatrix();
      for (const mesh of this.parts) mesh.setMatrixAt(index, this.matrix.matrix);
    });
    for (const mesh of this.parts) {
      mesh.count = sites.length;
      mesh.visible = sites.length > 0;
      if (sites.length) {
        mesh.instanceMatrix.clearUpdateRanges();
        mesh.instanceMatrix.addUpdateRange(0, sites.length * 16);
        mesh.instanceMatrix.needsUpdate = true;
      }
    }
  }

  /** Enables Three.js frustum culling on static fixed-site mounts with extra margin for mirrors and shadows. */
  enableFrustumCull(padRadius = 8): void {
    for (const mesh of this.parts) {
      mesh.computeBoundingSphere();
      if (mesh.boundingSphere) mesh.boundingSphere.radius += padRadius;
      mesh.frustumCulled = true;
    }
  }

  /**
   * A prop drawn at the generator's full mesh has a reduced copy for the shadow pass and the road's mirror: the full
   * mesh then shows in the picture only (`pictureOnly`), the copy never in the picture (`passesOnly`).
   */
  pictureOnly(): void {
    for (const mesh of this.parts) {
      mesh.userData.pictureOnly = true;
      mesh.layers.disable(OPTICS_LAYER);
    }
  }

  passesOnly(): void {
    for (const mesh of this.parts) mesh.layers.disable(0);
  }

  dispose(): void {
    for (const mesh of this.parts) mesh.dispose();
    for (const geometry of this.geometries) geometry.dispose();
    for (const material of this.materials) material.dispose();
    for (const texture of this.textures) texture.dispose();
  }
}
