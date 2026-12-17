import * as THREE from "three";
import type { BuildingPlace } from "../buildings/layout.ts";
import { kitchenVents } from "../kitchenVents.ts";

export function ventSteam(boxes: readonly BuildingPlace[], loaded: ReadonlySet<string>) {
  const vents = kitchenVents(boxes);
  const pos: number[] = [], tex: number[] = [], phases: number[] = [], channels: number[] = [], indices: number[] = [];
  for (const {x,y,z,phase,channel} of vents) {
    const n = pos.length / 3;
    for (const [u, h] of [[0, 0], [1, 0], [1, 1], [0, 1]]) {
      pos.push(x + (u - 0.5) * 1.3, y + h * 1.8, z);
      tex.push(u, h);
      phases.push(phase);
      channels.push(channel);
    }
    indices.push(n, n + 1, n + 2, n, n + 2, n + 3);
  }
  const geom = new THREE.BufferGeometry();
  geom.setIndex(indices);
  geom.setAttribute("position", new THREE.Float32BufferAttribute(pos, 3));
  geom.setAttribute("uv", new THREE.Float32BufferAttribute(tex, 2));
  geom.setAttribute("phase", new THREE.Float32BufferAttribute(phases, 1));
  geom.setAttribute("source", new THREE.Float32BufferAttribute(channels, 1));
  const seconds = { value: 0 };
  const online = { value: new THREE.Vector2() };
  const mat = new THREE.ShaderMaterial({
    uniforms: { seconds, online }, transparent: true, depthWrite: false, side: THREE.DoubleSide,
    vertexShader: `attribute float phase; attribute float source; uniform vec2 online; varying vec2 coord; varying float seed;
      void main() {
        coord=uv; seed=phase;
        gl_Position=mix(online.x,online.y,source)>.5 ? projectionMatrix*modelViewMatrix*vec4(position,1.) : vec4(2.,2.,2.,1.);
      }`,
    fragmentShader: `varying vec2 coord; varying float seed; uniform float seconds;
      void main() {
        float h=coord.y;
        float drift=sin(7.2*h-seconds*1.3+seed)*0.1*h+0.09*h;
        float width=0.039+0.19*h;
        float across=(coord.x-0.5-drift)/width;
        float cloud=exp(-across*across);
        cloud*=smoothstep(0.0,0.12,h)*(1.0-smoothstep(0.22,1.0,h));
        float curl=0.63+0.37*sin(12.0*h-2.0*seconds+sin(coord.x*4.1+seed));
        gl_FragColor=vec4(0.71,0.61,0.48,cloud*curl*0.25);
        #include <colorspace_fragment>
      }`,
  });
  const mesh = new THREE.Mesh(geom, mat);
  mesh.visible = vents.length > 0;
  return { mesh, update(time: number) {
    seconds.value=time;
    online.value.set(Number(loaded.has("bao")),Number(loaded.has("bao-corner")));
  }, dispose() { geom.dispose(); mat.dispose(); } };
}
