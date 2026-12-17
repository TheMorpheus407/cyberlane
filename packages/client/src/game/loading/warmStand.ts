// The last step behind the loading screen (matchLoader.ts): what the match will draw is drawn once, so that no shader
// is compiled and no texture uploaded in the first seconds of play. For one frame nothing in the scene is culled; for
// a few frames one figure of every seat and one model of every Drone and neutral of the map stand at the camera, in
// both levels of detail. The screen hides all of it.
import * as THREE from "three";
import { TEAM_COLOR } from "../colors.ts";
import type { FigureInstance, FigureLibrary } from "../figures.ts";
import type { UnitTemplate } from "../unitModels.ts";
import { UnitModelLayer } from "../unitModels.ts";
import { UnitAnimator } from "../unitAnim.ts";

/** Frames the stand stays: near and far detail, twice. */
const STAND_FRAMES = 4;

export interface StandCast {
  figure: string;
  team: "A" | "B";
}

export class WarmStand {
  private readonly scene: THREE.Scene;
  private readonly group = new THREE.Group();
  private readonly figures: FigureInstance[] = [];
  private readonly models: UnitModelLayer;
  private readonly units: { tpl: UnitTemplate; anim: UnitAnimator }[];
  private readonly color = new THREE.Color(TEAM_COLOR.A);
  private culled: THREE.Object3D[] = [];
  private frames = 0;

  constructor(scene: THREE.Scene, x: number, z: number, lib: FigureLibrary | null, cast: readonly StandCast[], units: readonly UnitTemplate[], outlines: boolean) {
    this.scene = scene;
    this.group.position.set(x, 0, z);
    cast.forEach((c, i) => {
      const f = lib?.create(c.figure, TEAM_COLOR[c.team]) ?? null;
      if (!f) return;
      f.object.position.x = (i - (cast.length - 1) / 2) * 1.6;
      this.group.add(f.object);
      this.figures.push(f);
    });
    scene.add(this.group);
    this.models = new UnitModelLayer(scene, outlines);
    this.units = units.map((tpl) => ({ tpl, anim: new UnitAnimator(tpl.entry, 0) }));
  }

  get done(): boolean {
    return this.frames >= STAND_FRAMES;
  }

  /** Before the frame is drawn. */
  before(time: number, seconds: number): void {
    if (this.done) return;
    const near = this.frames % 2 === 0;
    if (this.frames === 0) {
      this.scene.traverse((o) => {
        if (!o.frustumCulled) return;
        o.frustumCulled = false;
        this.culled.push(o);
      });
    }
    for (const f of this.figures) {
      f.setDetail(near);
      f.update(time, seconds, { alive: true, speed: 0, stunned: false, channel: null, victory: false });
    }
    this.models.begin(near);
    for (const u of this.units) this.models.draw(u.tpl, this.group.position.x, this.group.position.z, 0, 1, u.anim.update(time, 0), this.color);
    this.models.end();
  }

  /** After the frame was drawn. */
  after(): void {
    if (this.done) return;
    for (const o of this.culled) o.frustumCulled = true;
    this.culled = [];
    this.frames++;
    if (this.done) this.dispose();
  }

  dispose(): void {
    for (const o of this.culled) o.frustumCulled = true;
    this.culled = [];
    this.scene.remove(this.group);
    for (const f of this.figures) f.dispose();
    this.figures.length = 0;
    this.models.dispose();
  }
}
