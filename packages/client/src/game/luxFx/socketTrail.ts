// Ribbons that follow a point of LUX's skeleton: the Applicator's tip through a flourish or a sweep, the fibre
// end of her ponytail. Each trail samples its socket every frame (`trailPath.ts`) and is drawn with her ribbon
// shader, so the stroke is exactly where the limb went.
import * as THREE from "three";
import { figureWindowUniforms } from "../sudoFx/figureWindow.ts";
import { SUDO_MESH_VERT } from "../sudoFx/shaders.ts";
import { LUX_RIBBON_FRAG } from "./ribbonShader.ts";
import type { LuxSocket } from "./sockets.ts";
import { TrailPath } from "./trailPath.ts";

const MAX_TRAILS = 14;
const MAX_SAMPLES = 40;

export interface SocketTrailSpec {
  unitId: number;
  socket: LuxSocket;
  /** One of `RIBBON`. */
  variant: number;
  halfWidth: number;
  /** Seconds the trail keeps sampling from `now`; a trail with a `tag` is extended by starting it again. */
  record: number;
  /** Seconds the stroke takes to leave once sampling has ended. */
  fade: number;
  /** Samples older than this are dropped while sampling, so a standing trail keeps a fixed length; seconds. */
  window: number;
  teamHex: number;
  accentHex: number;
  intensity: number;
  /** A trail with a tag (non-zero) is found again and extended instead of started anew. */
  tag?: number;
  /** A path shorter than this is not drawn, so a trail on a resting limb shows nothing; metres. */
  minLength?: number;
  /** Samples without being drawn: a standing record of where the socket has been, for a stroke to take up. */
  hidden?: boolean;
  /**
   * Starts the stroke with what the trail of this tag has recorded since this time, so a stroke that is asked for
   * in the middle of a swing shows the swing from its beginning.
   */
  takeUp?: { tag: number; since: number };
}

interface Trail {
  active: boolean;
  mesh: THREE.Mesh<THREE.BufferGeometry, THREE.ShaderMaterial>;
  path: TrailPath;
  positions: Float32Array;
  uvs: Float32Array;
  spec: SocketTrailSpec;
  recordUntil: number;
}

/** Resolves one of LUX's sockets to a world position; false when the figure is not drawn. */
export type SocketWorld = (unitId: number, socket: LuxSocket, out: THREE.Vector3) => boolean;

export class SocketTrailPool {
  private readonly trails: Trail[];
  private readonly tmp = new THREE.Vector3();
  private readonly view = new THREE.Vector3();

  private readonly socketWorld: SocketWorld;

  constructor(scene: THREE.Scene, socketWorld: SocketWorld) {
    this.socketWorld = socketWorld;
    const indices: number[] = [];
    for (let i = 0; i < MAX_SAMPLES - 1; i++) indices.push(i * 2, i * 2 + 1, i * 2 + 2, i * 2 + 1, i * 2 + 3, i * 2 + 2);
    this.trails = Array.from({ length: MAX_TRAILS }, () => {
      const positions = new Float32Array(MAX_SAMPLES * 6);
      const uvs = new Float32Array(MAX_SAMPLES * 4);
      const geometry = new THREE.BufferGeometry();
      geometry.setAttribute("position", new THREE.BufferAttribute(positions, 3).setUsage(THREE.DynamicDrawUsage));
      geometry.setAttribute("uv", new THREE.BufferAttribute(uvs, 2).setUsage(THREE.DynamicDrawUsage));
      geometry.setAttribute("normal", new THREE.BufferAttribute(new Float32Array(MAX_SAMPLES * 6), 3));
      geometry.setIndex(indices);
      geometry.setDrawRange(0, 0);
      const material = new THREE.ShaderMaterial({
        uniforms: {
          uTeam: { value: new THREE.Color(0xffffff) },
          uAccent: { value: new THREE.Color(0xffffff) },
          uParam: { value: new THREE.Vector4(0, 0, 1, 0) },
          uTime: { value: 0 },
          ...figureWindowUniforms,
        },
        vertexShader: SUDO_MESH_VERT,
        fragmentShader: LUX_RIBBON_FRAG,
        transparent: true,
        depthWrite: false,
        blending: THREE.CustomBlending,
        blendEquation: THREE.AddEquation,
        blendSrc: THREE.OneFactor,
        blendDst: THREE.OneMinusSrcAlphaFactor,
        side: THREE.DoubleSide,
      });
      const mesh = new THREE.Mesh(geometry, material);
      mesh.visible = false;
      mesh.frustumCulled = false;
      mesh.renderOrder = 8.74;
      scene.add(mesh);
      const spec: SocketTrailSpec = { unitId: -1, socket: "applicator", variant: 0, halfWidth: 0.1, record: 0, fade: 0.2, window: 1, teamHex: 0xffffff, accentHex: 0xffffff, intensity: 1 };
      return { active: false, mesh, path: new TrailPath(MAX_SAMPLES), positions, uvs, spec, recordUntil: 0 };
    });
  }

  /** The ribbon material, for the shader warm-up. */
  get material(): THREE.Material {
    return this.trails[0].mesh.material;
  }

  /** Trails that are drawn, for the density budget. */
  get liveCount(): number {
    let n = 0;
    for (const t of this.trails) if (t.active && !t.spec.hidden) n++;
    return n;
  }

  /** Starts a trail on a socket, or extends the running trail of the same tag. */
  start(now: number, spec: SocketTrailSpec): void {
    const tag = spec.tag ?? 0;
    let trail = tag !== 0 ? this.trails.find((t) => t.active && t.spec.tag === tag) : undefined;
    if (!trail) {
      trail = this.trails.find((t) => !t.active) ?? this.trails.reduce((a, b) => (a.recordUntil <= b.recordUntil ? a : b));
      trail.path.clear();
      const record = spec.takeUp;
      const recorded = record ? this.trails.find((t) => t.active && t.spec.tag === record.tag) : undefined;
      if (record && recorded) trail.path.copyFrom(recorded.path, record.since);
    }
    trail.active = true;
    trail.spec = spec;
    trail.recordUntil = now + spec.record;
    const u = trail.mesh.material.uniforms;
    u.uTeam.value.setHex(spec.teamHex);
    u.uAccent.value.setHex(spec.accentHex);
  }

  update(now: number, camera: THREE.Camera): void {
    camera.getWorldDirection(this.view);
    for (const trail of this.trails) {
      if (!trail.active) continue;
      const { spec, path, mesh } = trail;
      const sampling = now <= trail.recordUntil;
      if (sampling) {
        if (this.socketWorld(spec.unitId, spec.socket, this.tmp)) path.push(this.tmp.x, this.tmp.y, this.tmp.z, now);
        path.dropBefore(now - spec.window);
      }
      if (spec.hidden) {
        mesh.visible = false;
        trail.active = sampling;
        continue;
      }
      const leaving = sampling ? 0 : (now - trail.recordUntil) / Math.max(0.02, spec.fade);
      if (leaving >= 1) {
        trail.active = false;
        mesh.visible = false;
        continue;
      }
      const vertices = path.writeRibbon(trail.positions, trail.uvs, spec.halfWidth, this.view.x, this.view.y, this.view.z);
      mesh.visible = vertices >= 4 && path.travelled() >= (spec.minLength ?? 0);
      if (!mesh.visible) continue;
      mesh.geometry.setDrawRange(0, (vertices / 2 - 1) * 6);
      mesh.geometry.attributes.position.needsUpdate = true;
      mesh.geometry.attributes.uv.needsUpdate = true;
      const u = mesh.material.uniforms;
      u.uTime.value = now % 600;
      // While it samples the stroke stands whole; after that it leaves from its tail (the shader's dissolve).
      u.uParam.value.set(0.3 + 0.7 * leaving, 0, spec.intensity, spec.variant);
    }
  }

  dispose(): void {
    for (const trail of this.trails) {
      trail.mesh.removeFromParent();
      trail.mesh.geometry.dispose();
      trail.mesh.material.dispose();
    }
  }
}
