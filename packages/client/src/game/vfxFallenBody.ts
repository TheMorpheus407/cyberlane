import * as THREE from "three";
import type { BodyContact } from "./bodyContact.ts";
import type { FigureInstance } from "./figures.ts";
import { fallFrame, gearPower } from "./vfxElimination.ts";
import { GearSeams } from "./vfxGearSeams.ts";
import { FallPose } from "./vfxFallPose.ts";

const LYING = { alive: false, speed: 0, stunned: false, channel: null, victory: false } as const;

export class FallenBody {
  private readonly group: THREE.Group;
  private readonly body: THREE.Object3D;
  private readonly figure: FigureInstance | null;
  private readonly start: number;
  private readonly realStart = performance.now() / 1000;
  private readonly localMaterials: THREE.Material[] = [];
  private readonly seams: GearSeams | null;
  private readonly pose: FallPose | null;
  private readonly contact?: BodyContact;
  private readonly expires: number;

  constructor(group: THREE.Group, body: THREE.Object3D, figure: FigureInstance | null, start: number, team: number, contact?: BodyContact) {
    this.contact = contact;
    this.group = group;
    this.body = body;
    this.figure = figure;
    this.start = start;
    body.visible = true;
    body.traverse(part => {
      if (!(part instanceof THREE.Mesh)) return;
      if (part.material.transparent) {
        // The baked contact shadow belongs under the feet and must not tip up with the body.
        if (!figure) part.visible = false;
        return;
      }
      // Opening poses and graybox bodies share materials with living players.
      const material: THREE.Material = figure ? part.material : part.material.clone();
      if (!figure) {
        if (material instanceof THREE.ShaderMaterial && part.material instanceof THREE.ShaderMaterial) {
          // The atlas and scene lighting stay shared. Only this copy's power drains.
          material.uniforms = { ...part.material.uniforms };
          if (material.uniforms.ledPower) material.uniforms.ledPower = { value: 1 };
        }
        this.localMaterials.push(material);
        part.material = material;
      }
      part.renderOrder = 3;
      // The local player's figure marks bit two for its occluded silhouette; a fallen body keeps that mark,
      // otherwise the silhouette pass paints the whole lying figure in the team colour.
      const own = material.stencilWrite ? material.stencilRef & material.stencilWriteMask & 2 : 0;
      material.stencilWrite = true;
      material.stencilRef = 1 | own;
      material.stencilWriteMask = 1 | own;
      material.stencilZPass = THREE.ReplaceStencilOp;
    });
    this.seams = figure ? new GearSeams(figure.object, team) : null;
    this.pose = figure ? new FallPose(figure.object) : null;
    if (this.seams) group.add(this.seams.mesh);
    figure?.director.death(start);
    this.expires = start + (figure?.director.deathSeconds ?? 0.44) + 1.2;
  }

  draw(time: number, seconds: number, near: boolean): boolean {
    if (time >= this.expires) return false;
    // A busy frame can be presented well after its animation callback's timestamp.
    const age = Math.max(time - this.start, performance.now() / 1000 - this.realStart);
    this.contact?.update(this.start + age);
    const power = gearPower(age);
    const frame = fallFrame(age);
    if (this.figure) {
      this.figure.setDetail(near);
      this.pose?.beforeMixer();
      this.figure.update(this.start + age, seconds, LYING);
      this.pose?.draw(frame);
      this.seams?.draw(power);
    } else {
      this.body.rotation.x = -1.48 * frame.fall;
      this.body.rotation.z = 0.14 * frame.contact;
      this.body.position.y = 0.30 * frame.fall;
      for (const m of this.localMaterials) {
        if (m instanceof THREE.ShaderMaterial && m.uniforms.ledPower) m.uniforms.ledPower.value = power;
        if (m instanceof THREE.MeshLambertMaterial) m.emissiveIntensity = power;
      }
    }
    return true;
  }

  dispose(): void {
    this.group.removeFromParent();
    this.seams?.dispose();
    this.figure?.dispose();
    for (const m of this.localMaterials) m.dispose();
  }
}
