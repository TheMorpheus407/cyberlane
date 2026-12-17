import * as THREE from "three";

// A bevel on the shoulder guard and a shorter strip on the opposite cuff, drawn along the posed bones.
export class GearSeams {
  readonly mesh: THREE.Mesh<THREE.BufferGeometry, THREE.ShaderMaterial>;
  private readonly joints: (THREE.Object3D | undefined)[];
  private readonly points = Array.from({ length: 4 }, () => new THREE.Vector3());

  constructor(body: THREE.Object3D, team: number) {
    this.joints = ["rightUpperArm", "rightLowerArm", "leftLowerArm", "leftHand"].map(name => body.getObjectByName(name));
    const geometry = new THREE.BufferGeometry();
    const vertices: number[] = [];
    const index: number[] = [];
    for (let arm = 0; arm < 2; arm++) {
      const base = vertices.length / 3;
      // The slanted cut and broad lit face remain distinct at the far LOD.
      vertices.push(0.05, 0, arm, 0.19, 0.073, arm, 0.76, 0.049, arm, 0.93, -0.008, arm, 0.34, -0.068, arm);
      index.push(base, base + 1, base + 2, base, base + 2, base + 4, base + 4, base + 2, base + 3);
    }
    geometry.setAttribute("position", new THREE.Float32BufferAttribute(vertices, 3));
    geometry.setIndex(index);
    const material = new THREE.ShaderMaterial({
      uniforms: { joints: { value: this.points }, ink: { value: new THREE.Color(team) }, power: { value: 1 } },
      transparent: true, side: THREE.DoubleSide, depthWrite: false,
      vertexShader: `
        uniform vec3 joints[4];
        varying float bevel;
        void main() {
          int i = int(position.z) * 2;
          vec3 a = (viewMatrix * vec4(joints[i], 1.0)).xyz;
          vec3 b = (viewMatrix * vec4(joints[i+1], 1.0)).xyz;
          vec2 d = b.xy - a.xy;
          vec3 p = mix(a, b, position.x);
          p.xy += vec2(-d.y, d.x) / max(length(d), 0.001) * position.y;
          p.z += 0.13;
          bevel = position.y;
          gl_Position = projectionMatrix * vec4(p, 1.0);
        }`,
      fragmentShader: `
        varying float bevel;
        uniform vec3 ink;
        uniform float power;
        void main() {
          vec3 face = mix(ink * 0.30, ink, step(-0.012, bevel));
          face = mix(face, vec3(0.90), 0.64 * step(0.023, bevel));
          gl_FragColor = vec4(face, power);
          #include <colorspace_fragment>
        }`,
    });
    this.mesh = new THREE.Mesh(geometry, material);
    this.mesh.frustumCulled = false;
    this.mesh.renderOrder = 5;
  }

  draw(power: number): void {
    this.mesh.visible = power > 0 && this.joints.every(joint => joint !== undefined);
    if (!this.mesh.visible) return;
    this.joints.forEach((joint, index) => joint?.getWorldPosition(this.points[index]));
    this.mesh.material.uniforms.power.value = power;
  }

  dispose(): void {
    this.mesh.geometry.dispose();
    this.mesh.material.dispose();
  }
}
