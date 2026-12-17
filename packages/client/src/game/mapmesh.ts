import * as THREE from "three";
import type { MapData } from "@cyberlane/protocol";
import type { FogField } from "./fog.ts";
import { FOG_GLSL } from "./worldShaders.ts";
import { walkField, fieldBytes } from "./world/fields.ts";
import { surfaceTexture } from "./world/surfaces.ts";

export const WALL_HEIGHT = 0.8;

export interface MapView {
  group: THREE.Group;
  fogTexture: THREE.DataTexture;
  dispose(): void;
}

export function buildMapView(map: MapData, fog: FogField): MapView {
  const group = new THREE.Group();
  const size = new THREE.Vector2(map.width, map.height);
  const fogTexture = new THREE.DataTexture(fog.bytes, fog.cols, fog.rows, THREE.RedFormat, THREE.UnsignedByteType);
  fogTexture.magFilter = THREE.LinearFilter;
  fogTexture.minFilter = THREE.LinearFilter;
  fogTexture.needsUpdate = true;

  const field = walkField(map, .5);
  const navigation = new THREE.DataTexture(fieldBytes(field), field.cols, field.rows, THREE.RedFormat);
  navigation.minFilter = navigation.magFilter = THREE.LinearFilter;
  navigation.unpackAlignment = 1;
  navigation.needsUpdate = true;
  const asphalt = surfaceTexture("lane", true);
  const geometry = new THREE.PlaneGeometry(map.width,map.height).rotateX(-Math.PI/2).translate(map.width/2,0,map.height/2);
  const material = new THREE.ShaderMaterial({
    defines: { GROUND_FOG: 1 },
    uniforms: { fogMap: { value: fogTexture }, mapSize: { value: size },
      navigation: { value: navigation }, asphalt: { value: asphalt } },
    vertexShader: `varying vec2 xz;
      void main() { xz = position.xz; gl_Position = projectionMatrix * modelViewMatrix * vec4(position,1.0); }`,
    fragmentShader: `${FOG_GLSL}
      varying vec2 xz;
      uniform sampler2D navigation, asphalt;
      void main() {
        float walk = 1.0-smoothstep(.48,.52,texture2D(navigation,xz/mapSize).r);
        vec3 stock = texture2D(asphalt,xz/9.).rgb;
        gl_FragColor = vec4(applyFog(mix(stock*.42,stock+vec3(.008,.013,.021),walk),xz),1.);
        #include <colorspace_fragment>
      }`,
  });
  group.add(new THREE.Mesh(geometry,material));
  return { group, fogTexture, dispose() {
    geometry.dispose();
    material.dispose();
    navigation.dispose();
    asphalt.dispose();
    fogTexture.dispose();
  } };
}
