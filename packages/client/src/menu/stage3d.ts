// Lazy-loaded 3D close-view stage renderer for Operatives that ship a high-detail `<id>_close.glb`.
// Only imported on demand when a close view opens (shop, room picker, result screen), never during match boot.
import * as THREE from "three";
import { GLTFLoader } from "three/examples/jsm/loaders/GLTFLoader.js";
import { clone as cloneSkinned } from "three/examples/jsm/utils/SkeletonUtils.js";
import type { FigureId } from "@cyberlane/protocol";
import deckUrl from "../../../../art/ui/gen/deck.webp?url";
import { FIGURE_CLOSE_URLS } from "../assets.ts";
import { FIGURE_TABLE } from "../figureTable.ts";
import type { FigureSpec, MeshSlotSpec } from "../game/figures.ts";
import {
  createFigureMaterial,
  createFigureOutlineMaterial,
  FACE_EXPR_UV_OFFSET,
  inferMaterialKind,
  NEUTRAL_ORM_TEX,
  ZERO_LED_TEX,
} from "../game/figureShader.ts";
import { SpringChain } from "../game/spring.ts";
import { blendHeadNormals, ledMaskTexture, smoothedNormals } from "../game/toon.ts";
import { stageFrame, type StageSurface } from "./stageLayout.ts";
import { evaluateStagePose, STAGE_POSES } from "./stagePoses.ts";

const SPINNER_AXIS = new THREE.Vector3(0, 0.1961, -0.9806).normalize();

interface CloseTemplate {
  id: string;
  spec: FigureSpec;
  scene: THREE.Group;
  slots: Map<THREE.Mesh, MeshSlotSpec[]>;
  clips: Map<string, THREE.AnimationClip>;
}

const loader = new GLTFLoader();
const templateCache = new Map<string, Promise<CloseTemplate | null>>();

const SHADOW_VERT = /* glsl */ `
varying vec2 vUv;
void main() {
  vUv = uv;
  gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
}`;

const SHADOW_FRAG = /* glsl */ `
varying vec2 vUv;
void main() {
  float d = length((vUv - 0.5) * 2.0);
  float a = smoothstep(1.0, 0.12, d) * 0.58;
  gl_FragColor = vec4(0.015, 0.04, 0.095, a);
}`;

function loadCloseTemplate(id: string): Promise<CloseTemplate | null> {
  const cached = templateCache.get(id);
  if (cached) return cached;
  const p = (async (): Promise<CloseTemplate | null> => {
    const url = FIGURE_CLOSE_URLS[id];
    const spec = FIGURE_TABLE.figures[id];
    if (!url || !spec) return null;
    try {
      const gltf = await loader.loadAsync(url);
      const scene = gltf.scene;
      scene.updateMatrixWorld(true);
      let body: THREE.SkinnedMesh | null = null;
      scene.traverse((o) => {
        const m = o as THREE.SkinnedMesh;
        if (m.isSkinnedMesh && (!body || m.geometry.getAttribute("position").count > body.geometry.getAttribute("position").count)) {
          body = m;
        }
      });
      const tpl: CloseTemplate = {
        id,
        spec,
        scene,
        slots: new Map(),
        clips: new Map(),
      };
      const meshes: THREE.Mesh[] = [];
      scene.traverse((o) => {
        if ((o as THREE.Mesh).isMesh) meshes.push(o as THREE.Mesh);
      });
      for (const m of meshes) {
        const rawMats = Array.isArray(m.material) ? (m.material as THREE.MeshStandardMaterial[]) : [m.material as THREE.MeshStandardMaterial];
        const geo = m.geometry as THREE.BufferGeometry;
        const isBody = m === body;
        const hasHeadSkin = isBody || rawMats.some((mat) => {
          const k = inferMaterialKind(m.name, mat.name, isBody);
          return k === "face" || k === "skin";
        });
        if (!geo.getAttribute("normal")) geo.computeVertexNormals();
        const toonN = smoothedNormals(geo, hasHeadSkin ? 3 : 0);
        if (hasHeadSkin) {
          const hc = new THREE.Vector3().fromArray(spec.head).add(new THREE.Vector3().fromArray(spec.headTop)).multiplyScalar(0.5);
          const hr = (spec.headTop[1] - spec.head[1]) * 0.5;
          blendHeadNormals(m, toonN, {
            center: hc,
            radii: new THREE.Vector3(hr * 0.78, hr * 1.05, hr * 0.85),
            neckY: spec.neck[1],
          });
        }
        geo.setAttribute("toonNormal", new THREE.BufferAttribute(toonN, 3));
        geo.setAttribute("outlineNormal", new THREE.BufferAttribute(smoothedNormals(geo, hasHeadSkin ? 2 : 0), 3));

        const slotSpecs: MeshSlotSpec[] = [];
        for (const mat of rawMats) {
          const kind = inferMaterialKind(m.name, mat.name, isBody);
          const base = (mat.map as THREE.Texture | null) ?? ZERO_LED_TEX;
          base.colorSpace = THREE.SRGBColorSpace;
          base.anisotropy = 8;

          let led: THREE.Texture = ZERO_LED_TEX;
          const ledSrc = mat.emissiveMap;
          if (ledSrc) {
            const w = (ledSrc.image as { width?: number } | undefined)?.width ?? 0;
            if (w > 128) {
              led = ledMaskTexture(ledSrc.image as ImageBitmap, 2048);
              if ("close" in (ledSrc.image as object) && typeof (ledSrc.image as ImageBitmap).close === "function") {
                (ledSrc.image as ImageBitmap).close();
              }
            } else {
              led = ledSrc;
              led.colorSpace = THREE.NoColorSpace;
              led.magFilter = THREE.NearestFilter;
              led.minFilter = THREE.NearestFilter;
              led.generateMipmaps = false;
              led.needsUpdate = true;
            }
          }

          let orm: THREE.Texture = NEUTRAL_ORM_TEX;
          const ormSrc = mat.roughnessMap ?? mat.metalnessMap ?? mat.aoMap;
          if (ormSrc) {
            orm = ormSrc;
            orm.colorSpace = THREE.NoColorSpace;
            orm.anisotropy = 4;
          }

          let normal: THREE.Texture | null = null;
          if (mat.normalMap) {
            normal = mat.normalMap;
            normal.colorSpace = THREE.NoColorSpace;
            normal.anisotropy = 8;
          }

          slotSpecs.push({ base, led, orm, normal, kind, matName: mat.name });
          mat.dispose();
        }
        tpl.slots.set(m, slotSpecs);
      }
      for (const clip of gltf.animations) tpl.clips.set(clip.name, clip);
      return tpl;
    } catch (err) {
      console.warn(`Close-view stage model "${id}" unavailable; keeping static stage image`, err);
      return null;
    }
  })();
  templateCache.set(id, p);
  return p;
}

class ActiveStage {
  private readonly parent: HTMLElement;
  private readonly surface: StageSurface;
  private readonly tpl: CloseTemplate;
  private readonly deck: HTMLImageElement;
  private readonly canvas: HTMLCanvasElement;
  private readonly renderer: THREE.WebGLRenderer;
  private readonly scene = new THREE.Scene();
  private readonly camera = new THREE.PerspectiveCamera(26, 1, 0.1, 40);
  private readonly root = new THREE.Group();
  private readonly model: THREE.Object3D;
  private readonly mixer: THREE.AnimationMixer;
  private readonly springs: SpringChain[] = [];
  private readonly helpers: [THREE.Object3D, THREE.Object3D][] = [];
  private readonly mats: THREE.ShaderMaterial[] = [];
  private readonly faceMats: THREE.ShaderMaterial[] = [];
  private readonly spinnerBone: THREE.Object3D | null;
  private spinnerAngle = 0;
  private readonly outlineUniforms = {
    widthPx: { value: 2.0 },
    resolution: { value: new THREE.Vector2(800, 800) },
    inkColor: { value: new THREE.Color("#14111e") },
  };
  private readonly resizeObs: ResizeObserver;
  private readonly intersectObs: IntersectionObserver | null;
  private readonly boneMap = new Map<string, THREE.Object3D>();
  private readonly restQuats = new Map<string, THREE.Quaternion>();
  private readonly footBones: THREE.Object3D[] = [];
  private readonly tailBones: THREE.Object3D[] = [];
  private readonly restFootMinY: number;
  private readonly hasCustomPose: boolean;
  private readonly tmpVec = new THREE.Vector3();
  private readonly tmpEuler = new THREE.Euler();
  private poseTime = 0;
  private raf = 0;
  private lastMs = 0;
  private visible = true;
  private disposed = false;
  private baseYaw = -0.18;
  private userYaw = 0;
  private dragStartX = 0;
  private dragStartYaw = 0;
  private dragging = false;

  constructor(parent: HTMLElement, surface: StageSurface, tpl: CloseTemplate, fallbackImg: HTMLImageElement) {
    this.parent = parent;
    this.surface = surface;
    this.tpl = tpl;

    // Backdrop deck image (keeps `.character-stage img` valid for layout checks and aligns the pad mathematically).
    this.deck = document.createElement("img");
    this.deck.className = "stage-scene stage-deck";
    this.deck.alt = "";
    this.deck.draggable = false;
    this.deck.src = deckUrl;
    this.deck.style.cssText = "position:absolute;inset:0;width:100%;height:100%;object-fit:cover;pointer-events:none;";

    this.canvas = document.createElement("canvas");
    this.canvas.className = "stage-3d-canvas";
    this.canvas.style.cssText = `position:absolute;inset:0;width:100%;height:100%;display:block;${surface === "shop" ? "cursor:grab;" : "pointer-events:none;"}`;

    this.renderer = new THREE.WebGLRenderer({ canvas: this.canvas, antialias: true, alpha: true, powerPreference: "high-performance" });
    this.renderer.setClearColor(0x000000, 0);

    // Clone skinned hierarchy with independent materials, mixer and springs.
    this.model = cloneSkinned(tpl.scene);
    const srcMeshes: THREE.Mesh[] = [];
    tpl.scene.traverse((o) => { if ((o as THREE.Mesh).isMesh) srcMeshes.push(o as THREE.Mesh); });
    const dstMeshes: THREE.Mesh[] = [];
    this.model.traverse((o) => { if ((o as THREE.Mesh).isMesh) dstMeshes.push(o as THREE.Mesh); });

    // Canonical signature neon rose-magenta (matches splash image and stage paintings).
    const teamColor = new THREE.Color(0xff4fd8);
    const faceY = tpl.spec.head[1] ?? tpl.spec.height * 0.84;
    dstMeshes.forEach((m, i) => {
      m.frustumCulled = false;
      const slotSpecs = tpl.slots.get(srcMeshes[i]) ?? [];
      const createdMats: THREE.ShaderMaterial[] = [];
      const createdOutlines: THREE.ShaderMaterial[] = [];
      for (const sp of slotSpecs) {
        const mat = createFigureMaterial({
          baseMap: sp.base,
          ledMap: sp.led,
          ormMap: sp.orm,
          normalMap: sp.normal,
          kind: sp.kind,
          teamColor,
          stageMode: true,
          faceY,
          ledCore: 0.68,
        });
        this.mats.push(mat);
        createdMats.push(mat);
        const olMat = createFigureOutlineMaterial(sp.base, sp.kind, this.outlineUniforms);
        this.mats.push(olMat);
        createdOutlines.push(olMat);
        if (sp.kind === "face") this.faceMats.push(mat, olMat);
      }
      m.material = createdMats.length === 1 ? createdMats[0] : createdMats;
      if (slotSpecs.length === 1 && slotSpecs[0].kind === "face") return;
      const olMatProp = createdOutlines.length === 1 ? createdOutlines[0] : createdOutlines;
      const skinned = m as THREE.SkinnedMesh;
      const ol = skinned.isSkinnedMesh
        ? (() => {
            const sk = new THREE.SkinnedMesh(m.geometry, olMatProp);
            sk.bind(skinned.skeleton, skinned.bindMatrix);
            return sk;
          })()
        : new THREE.Mesh(m.geometry, olMatProp);
      ol.frustumCulled = false;
      m.add(ol);
    });
    this.spinnerBone = this.model.getObjectByName("tail_spinner") ?? null;

    this.root.add(this.model);

    // Soft grounded shadow disc on the deck pad directly beneath the boots/sneakers.
    const shadowRadius = tpl.spec.height > 2.0 ? 0.68 : 0.50;
    const shadowGeo = new THREE.PlaneGeometry(shadowRadius * 2, shadowRadius * 2);
    shadowGeo.rotateX(-Math.PI / 2);
    const shadowMat = new THREE.ShaderMaterial({
      vertexShader: SHADOW_VERT,
      fragmentShader: SHADOW_FRAG,
      transparent: true,
      depthWrite: false,
    });
    this.mats.push(shadowMat);
    const shadow = new THREE.Mesh(shadowGeo, shadowMat);
    shadow.position.set(0, 0.002, 0);
    this.root.add(shadow);
    this.scene.add(this.root);

    this.hasCustomPose = Boolean(STAGE_POSES[tpl.id]);
    this.model.traverse((o) => {
      if ((o as THREE.Bone).isBone && o.name) {
        this.boneMap.set(o.name, o);
        this.restQuats.set(o.name, o.quaternion.clone());
      }
    });
    for (const nm of ["leftFoot", "rightFoot", "leftToes", "rightToes"]) {
      const b = this.boneMap.get(nm);
      if (b) this.footBones.push(b);
    }
    this.root.updateMatrixWorld(true);
    let minY = Infinity;
    for (const fb of this.footBones) {
      fb.getWorldPosition(this.tmpVec);
      if (this.tmpVec.y < minY) minY = this.tmpVec.y;
    }
    this.restFootMinY = Number.isFinite(minY) ? minY : 0;

    const tailChainNames = (tpl.spec.springChains?.tail?.bones ?? []).slice(0, -1);
    for (const bn of tailChainNames) {
      const b = this.model.getObjectByName(bn);
      if (b) this.tailBones.push(b);
    }

    this.mixer = new THREE.AnimationMixer(this.model);
    if (!this.hasCustomPose) {
      const idleClip = tpl.clips.get("idle") ?? tpl.clips.values().next().value;
      if (idleClip) this.mixer.clipAction(idleClip).play();
    }

    for (const h of tpl.spec.helpers ?? []) {
      const hb = this.model.getObjectByName(h);
      const jb = this.model.getObjectByName(h.slice(0, -4));
      if (hb && jb) this.helpers.push([hb, jb]);
    }
    for (const ch of Object.values(tpl.spec.springChains ?? {})) {
      const bones = ch.bones.map((b) => this.model.getObjectByName(b)).filter((b): b is THREE.Object3D => b !== undefined);
      if (bones.length < 2) continue;
      const cols = (tpl.spec.colliders ?? [])
        .map(([b, off, rad]) => ({ bone: this.model.getObjectByName(b) as THREE.Object3D, offset: new THREE.Vector3().fromArray(off), radius: rad }))
        .filter((c) => c.bone);
      this.springs.push(new SpringChain(bones, ch, cols));
    }

    // Settle pose and springs before the first frame so tails/cranes start smoothly curved.
    this.stepPose(0, true);
    for (let i = 0; i < 36; i++) this.stepPose(1 / 60, false);

    if (surface === "shop") this.bindOrbit();

    this.resizeObs = new ResizeObserver(() => {
      if (this.disposed) return;
      if (!this.parent.isConnected) { this.dispose(); return; }
      this.layout();
      this.schedule();
    });
    this.resizeObs.observe(parent);

    this.intersectObs = typeof IntersectionObserver !== "undefined"
      ? new IntersectionObserver((entries) => {
          this.visible = entries.some((e) => e.isIntersecting);
          if (this.visible) this.schedule();
          else this.pause();
        })
      : null;
    this.intersectObs?.observe(parent);
    document.addEventListener("visibilitychange", this.onVisibility);

    // Mount deck + 3D canvas, render immediately, then remove temporary static stage image once deck + canvas are ready.
    parent.appendChild(this.deck);
    parent.appendChild(this.canvas);
    this.layout();
    this.renderNow();
    fallbackImg.remove();
    parent.dataset.stageMode = "3d";
    this.schedule();
  }

  private bindOrbit(): void {
    const onDown = (e: PointerEvent): void => {
      if (e.button !== 0) return;
      this.dragging = true;
      this.dragStartX = e.clientX;
      this.dragStartYaw = this.userYaw;
      this.canvas.style.cursor = "grabbing";
      this.canvas.setPointerCapture(e.pointerId);
    };
    const onMove = (e: PointerEvent): void => {
      if (!this.dragging) return;
      this.userYaw = this.dragStartYaw + (e.clientX - this.dragStartX) * 0.011;
      this.applyCamera();
    };
    const onUp = (e: PointerEvent): void => {
      if (!this.dragging) return;
      this.dragging = false;
      this.canvas.style.cursor = "grab";
      if (this.canvas.hasPointerCapture(e.pointerId)) this.canvas.releasePointerCapture(e.pointerId);
    };
    const onDbl = (): void => {
      this.userYaw = 0;
      this.applyCamera();
    };
    this.canvas.addEventListener("pointerdown", onDown);
    this.canvas.addEventListener("pointermove", onMove);
    this.canvas.addEventListener("pointerup", onUp);
    this.canvas.addEventListener("pointercancel", onUp);
    this.canvas.addEventListener("dblclick", onDbl);
  }

  private laidOut = false;

  private readonly onVisibility = (): void => {
    if (document.hidden) this.pause();
    else this.schedule();
  };

  private layout(): void {
    const rect = this.parent.getBoundingClientRect();
    const w = Math.round(rect.width);
    const h = Math.round(rect.height);
    if (w < 2 || h < 2) {
      this.laidOut = false;
      this.pause();
      return;
    }
    this.laidOut = true;
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    this.renderer.setPixelRatio(dpr);
    this.renderer.setSize(w, h, false);
    this.outlineUniforms.resolution.value.set(w * dpr, h * dpr);
    this.outlineUniforms.widthPx.value = (this.surface === "result" ? 2.1 : 1.95) * dpr;

    const frame = stageFrame(this.surface, w, h, this.tpl.spec.height, this.tpl.id);
    this.deck.style.objectPosition = `${frame.objectPosX.toFixed(2)}% ${frame.objectPosY.toFixed(2)}%`;
    this.baseYaw = frame.yawRad;

    this.camera.fov = frame.fovDeg;
    this.camera.aspect = w / h;
    this.camera.clearViewOffset();
    if (Math.abs(frame.viewOffsetX) > 0.5) {
      this.camera.setViewOffset(w, h, frame.viewOffsetX, 0, w, h);
    }
    this.camera.updateProjectionMatrix();
    this.applyCamera(frame.distance, frame.cameraY, frame.targetY);
  }

  private lastDist = 5;
  private lastCamY = 1;
  private lastTargetY = 1;

  private applyCamera(dist = this.lastDist, camY = this.lastCamY, targetY = this.lastTargetY): void {
    this.lastDist = dist;
    this.lastCamY = camY;
    this.lastTargetY = targetY;
    const yaw = this.baseYaw + this.userYaw;
    this.camera.position.set(Math.sin(yaw) * dist, camY, Math.cos(yaw) * dist);
    this.camera.lookAt(0, targetY, 0);
  }

  private applyCustomPose(t: number): void {
    const evaluated = evaluateStagePose(this.tpl.id, t);
    if (!evaluated) return;
    for (const [name, rq] of this.restQuats) {
      const b = this.boneMap.get(name);
      if (b) b.quaternion.copy(rq);
    }
    for (const [name, [rx, ry, rz]] of Object.entries(evaluated.bones)) {
      const b = this.boneMap.get(name);
      if (!b) continue;
      this.tmpEuler.set(rx, ry, rz, "XYZ");
      b.quaternion.setFromEuler(this.tmpEuler);
    }
    const [lf, rf] = evaluated.fingers;
    const lfb = this.boneMap.get("leftFingers");
    if (lfb) {
      this.tmpEuler.set(0, 0, -lf, "XYZ");
      lfb.quaternion.setFromEuler(this.tmpEuler);
    }
    const rfb = this.boneMap.get("rightFingers");
    if (rfb) {
      this.tmpEuler.set(0, 0, rf, "XYZ");
      rfb.quaternion.setFromEuler(this.tmpEuler);
    }
    if (evaluated.tailCurve && this.tailBones.length === evaluated.tailCurve.length) {
      for (let i = 0; i < this.tailBones.length; i++) {
        const [ay, ax] = evaluated.tailCurve[i];
        this.tmpEuler.set(ax, ay, 0, "YXZ");
        this.tailBones[i].quaternion.setFromEuler(this.tmpEuler);
      }
    }
  }

  private groundFeet(): void {
    if (this.footBones.length === 0) return;
    this.model.position.y = 0;
    this.root.updateMatrixWorld(true);
    let minY = Infinity;
    for (const fb of this.footBones) {
      fb.getWorldPosition(this.tmpVec);
      if (this.tmpVec.y < minY) minY = this.tmpVec.y;
    }
    if (Number.isFinite(minY)) {
      this.model.position.y = this.restFootMinY - minY;
      this.root.updateMatrixWorld(true);
    }
  }

  private stepPose(dt: number, resetSprings: boolean): void {
    this.poseTime += dt;
    for (const s of this.springs) s.beforeMixer();
    if (this.hasCustomPose) this.applyCustomPose(this.poseTime);
    else this.mixer.update(dt);
    for (const s of this.springs) s.afterMixer();
    for (const [hb, jb] of this.helpers) hb.quaternion.identity().slerp(jb.quaternion, 0.5);
    if (this.spinnerBone) {
      this.spinnerAngle = (this.spinnerAngle + dt * 2.4) % (Math.PI * 2);
      this.spinnerBone.quaternion.setFromAxisAngle(SPINNER_AXIS, this.spinnerAngle);
    }
    if (this.faceMats.length > 0) {
      // Periodic natural blink on the close stage (110 ms gentle closed-eye smile every 4.4 s; victory smiles!).
      const blinkCycle = ((this.poseTime % 4.4) + 4.4) % 4.4;
      const expr = this.surface === "result" ? "happy" : blinkCycle > 4.29 ? "happy" : "smirk";
      const [ox, oy] = FACE_EXPR_UV_OFFSET[expr];
      for (const fm of this.faceMats) (fm.uniforms.exprOffset.value as THREE.Vector2).set(ox, oy);
    }
    this.groundFeet();
    if (this.springs.length > 0) {
      if (resetSprings) {
        for (const s of this.springs) s.reset();
      } else {
        let left = Math.min(dt, 0.08);
        while (left > 1e-6) {
          const h = Math.min(1 / 60, left);
          for (const s of this.springs) s.step(h);
          left -= h;
        }
      }
    }
  }

  private renderNow(): void {
    this.renderer.render(this.scene, this.camera);
  }

  private schedule(): void {
    if (this.disposed || !this.visible || !this.laidOut || document.hidden || this.raf !== 0) return;
    this.lastMs = performance.now();
    this.raf = requestAnimationFrame(this.tick);
  }

  private pause(): void {
    if (this.raf !== 0) {
      cancelAnimationFrame(this.raf);
      this.raf = 0;
    }
  }

  private readonly tick = (now: number): void => {
    this.raf = 0;
    if (this.disposed || document.hidden) return;
    if (!this.parent.isConnected) {
      this.dispose();
      return;
    }
    if (!this.visible || !this.laidOut) return;
    const dt = Math.min(0.05, Math.max(0.001, (now - this.lastMs) / 1000));
    this.lastMs = now;
    this.stepPose(dt, false);
    this.renderNow();
    this.raf = requestAnimationFrame(this.tick);
  };

  isConnected(): boolean {
    return !this.disposed && this.parent.isConnected;
  }

  dispose(): void {
    if (this.disposed) return;
    this.disposed = true;
    this.pause();
    document.removeEventListener("visibilitychange", this.onVisibility);
    this.resizeObs.disconnect();
    this.intersectObs?.disconnect();
    this.mixer.stopAllAction();
    this.mixer.uncacheRoot(this.model);
    for (const m of this.mats) m.dispose();
    this.renderer.dispose();
    this.renderer.forceContextLoss();
    this.canvas.remove();
    this.deck.remove();
    activeStages.delete(this);
  }
}

const activeStages = new Set<ActiveStage>();

function pruneDisconnected(): void {
  for (const s of activeStages) {
    if (!s.isConnected()) s.dispose();
  }
}

/**
 * Loads the Close LOD for `figure` on demand and mounts a live 3D stage over `deck.webp` inside `parent`.
 * Keeps `fallbackImg` visible until the first 3D frame is drawn, and leaves it untouched if loading or WebGL fails.
 */
export async function mountStage3d(
  parent: HTMLElement,
  figure: FigureId,
  surface: StageSurface,
  fallbackImg: HTMLImageElement,
): Promise<void> {
  pruneDisconnected();
  const tpl = await loadCloseTemplate(figure);
  if (!tpl || !parent.isConnected || parent.dataset.stageFigure !== figure) return;
  pruneDisconnected();
  try {
    const stage = new ActiveStage(parent, surface, tpl, fallbackImg);
    activeStages.add(stage);
  } catch (err) {
    console.warn(`3D close stage failed for "${figure}"; keeping static stage image`, err);
  }
}
