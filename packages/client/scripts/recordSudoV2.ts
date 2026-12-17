// Headless Vulkan WebGL Hero Critique & Proof Studio for SUDO V2.
// Renders SUDO V2 (`art/models/operatives/sudo/sudo_close.glb`) using the exact production
// `figureShader.ts`, `toon.ts`, `spring.ts`, and `stagePoses.ts` modules via an in-memory Vite server
// (zero changes to game/shop source files) and captures:
//   - Same-crop, same-size hero portrait matching `art/characters/splash/sudo.png` (3:4 mid-thigh to cat ears)
//   - Full-body studio stills (front, 3/4, back, left)
//   - All 4 live WebGL facial expressions (`smirk`, `focus`, `happy`, `startled`)
//   - Close-up hero part crops (headset+eyes, torso+lanyard, sculpted 5-finger hands, tablet, sneakers, tail spinner)
//   - Smooth 30 FPS close-camera MP4 showcase (`idle`, 3-hit `attack_ranged` combo chain, casts, uplink, 360° orbit)
//
// Usage:
//   SUDO_OUT=tmp/figures-hq/sudo_v2/webgl_r1 npx tsx packages/client/scripts/recordSudoV2.ts [--no-video]
import type { ChildProcess } from "node:child_process";
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative } from "node:path";
import { fileURLToPath } from "node:url";
import { createServer } from "vite";
import { recordStageFilm } from "./sudoStageFilm.ts";
import { launchChrome, Tab } from "./cdp.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const OUT = process.env.SUDO_OUT ?? join(repo, "tmp", "figures-hq", "sudo_v2", "webgl");
const SKIP_VIDEO = process.argv.includes("--no-video") || process.env.SUDO_NO_VIDEO === "1";

const STUDIO_HTML = `<!doctype html>
<html>
<head>
<meta charset="utf-8" />
<style>
  html, body { margin: 0; padding: 0; overflow: hidden; background: #192235; }
  canvas { display: block; width: 100vw; height: 100vh; }
</style>
</head>
<body>
<canvas id="c"></canvas>
<script type="module" src="/@sudo-studio-entry.ts"></script>
</body>
</html>`;

const STUDIO_ENTRY = `
import * as THREE from "three";
import { GLTFLoader } from "three/examples/jsm/loaders/GLTFLoader.js";
import { clone as cloneSkinned } from "three/examples/jsm/utils/SkeletonUtils.js";
import table from "/@fs/${join(repo, "art/models/operatives/operatives_table.json")}";
import {
  createFigureMaterial,
  createFigureOutlineMaterial,
  FACE_EXPR_UV_OFFSET,
  inferMaterialKind,
  NEUTRAL_ORM_TEX,
  ZERO_LED_TEX,
} from "/src/game/figureShader.ts";
import { SpringChain } from "/src/game/spring.ts";
import { blendHeadNormals, ledMaskTexture, smoothedNormals } from "/src/game/toon.ts";
import { evaluateStagePose } from "/src/menu/stagePoses.ts";

const SPINNER_AXIS = new THREE.Vector3(0, 0.1961, -0.9806).normalize();
const canvas = document.getElementById("c") as HTMLCanvasElement;
const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, alpha: false, preserveDrawingBuffer: true, powerPreference: "high-performance" });
renderer.setPixelRatio(1);
renderer.setSize(1024, 1024, false);

const scene = new THREE.Scene();

// Clean mid-slate twilight studio backdrop so dark ink outlines & charcoal streetwear both separate cleanly!
scene.background = new THREE.Color("#3a4d70");

// Subtle grounded studio stage disc + soft contact shadow
const floorMat = new THREE.MeshBasicMaterial({ color: 0x26344e, transparent: true, opacity: 0.82 });
const floorMesh = new THREE.Mesh(new THREE.CircleGeometry(1.55, 64).rotateX(-Math.PI / 2), floorMat);
floorMesh.position.y = -0.002;
scene.add(floorMesh);

const shadowDisc = new THREE.Mesh(
  new THREE.PlaneGeometry(1.18, 1.18).rotateX(-Math.PI / 2),
  new THREE.ShaderMaterial({
    vertexShader: "varying vec2 vUv; void main(){ vUv=uv; gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0); }",
    fragmentShader: "varying vec2 vUv; void main(){ float d=length((vUv-0.5)*2.0); float a=smoothstep(1.0,0.12,d); gl_FragColor=vec4(0.02,0.03,0.06,a*a*0.65); }",
    transparent: true,
    depthWrite: false,
  }),
);
shadowDisc.position.y = 0.0005;
scene.add(shadowDisc);

const ringMesh = new THREE.Mesh(
  new THREE.RingGeometry(0.68, 0.72, 64).rotateX(-Math.PI / 2),
  new THREE.MeshBasicMaterial({ color: 0xff5fd8, transparent: true, opacity: 0.48 }),
);
ringMesh.position.y = 0.001;
scene.add(ringMesh);

const camera = new THREE.PerspectiveCamera(26, 1, 0.05, 60);
scene.add(camera);
const root = new THREE.Group();
scene.add(root);

const outlineUniforms = {
  widthPx: { value: 2.1 },
  resolution: { value: new THREE.Vector2(1024, 1024) },
  inkColor: { value: new THREE.Color("#14111e") },
};

const spec = (table as any).figures.sudo;
const glbUrl = "/@fs/${join(repo, process.env.SUDO_STUDIO_ASSET ?? "art/models/operatives/sudo/sudo_close.glb")}";
const loader = new GLTFLoader();

async function boot() {
  const gltf = await loader.loadAsync(glbUrl);
  const srcScene = gltf.scene;
  srcScene.updateMatrixWorld(true);

  let body: THREE.SkinnedMesh | null = null;
  srcScene.traverse((o) => {
    const m = o as THREE.SkinnedMesh;
    if (m.isSkinnedMesh && (!body || m.geometry.getAttribute("position").count > body.geometry.getAttribute("position").count)) body = m;
  });

  const srcMeshes: THREE.Mesh[] = [];
  srcScene.traverse((o) => { if ((o as THREE.Mesh).isMesh) srcMeshes.push(o as THREE.Mesh); });
  const slotsMap = new Map<THREE.Mesh, any[]>();

  for (const m of srcMeshes) {
    const rawMats = Array.isArray(m.material) ? m.material : [m.material];
    const geo = m.geometry as THREE.BufferGeometry;
    const isBody = m === body;
    const hasHeadSkin = isBody || rawMats.some((rm) => {
      const k = inferMaterialKind(m.name, (rm as THREE.MeshStandardMaterial).name ?? "", false);
      return k === "face" || k === "skin";
    });
    if (!geo.getAttribute("normal")) geo.computeVertexNormals();
    const isCloth = /(hoodie|skirt|croptop|shorts|stocking|sneaker)/i.test(m.name);
    const toonN = smoothedNormals(geo, hasHeadSkin ? 4 : isCloth ? 3 : 0);
    if (hasHeadSkin) {
      const hc = new THREE.Vector3().fromArray(spec.head).add(new THREE.Vector3().fromArray(spec.headTop)).multiplyScalar(0.5);
      const hr = (spec.headTop[1] - spec.head[1]) * 0.5;
      blendHeadNormals(m, toonN, { center: hc, radii: new THREE.Vector3(hr * 0.78, hr * 1.05, hr * 0.85), neckY: spec.neck[1] });
    }
    geo.setAttribute("toonNormal", new THREE.BufferAttribute(toonN, 3));
    geo.setAttribute("outlineNormal", new THREE.BufferAttribute(smoothedNormals(geo, hasHeadSkin || isCloth ? 2 : 0), 3));

    const slotSpecs = [];
    for (const rawMat of rawMats) {
      const mat = rawMat as THREE.MeshStandardMaterial;
      const kind = inferMaterialKind(m.name, mat.name, isBody);
      const base = (mat.map as THREE.Texture | null) ?? ZERO_LED_TEX;
      base.colorSpace = THREE.SRGBColorSpace;
      base.anisotropy = 8;
      let led = ZERO_LED_TEX;
      if (mat.emissiveMap) {
        const img = mat.emissiveMap.image;
        if (img && img.width > 128) led = ledMaskTexture(img, 2048);
        else { led = mat.emissiveMap; led.colorSpace = THREE.NoColorSpace; }
      }
      let orm = NEUTRAL_ORM_TEX;
      const ormSrc = mat.roughnessMap ?? mat.metalnessMap ?? mat.aoMap;
      if (ormSrc) { orm = ormSrc; orm.colorSpace = THREE.NoColorSpace; orm.anisotropy = 8; }
      let normal: THREE.Texture | null = null;
      if (mat.normalMap) { normal = mat.normalMap; normal.colorSpace = THREE.NoColorSpace; normal.anisotropy = 8; }
      slotSpecs.push({ base, led, orm, normal, kind, name: mat.name });
    }
    slotsMap.set(m, slotSpecs);
  }

  const model = cloneSkinned(srcScene);
  const dstMeshes: THREE.Mesh[] = [];
  model.traverse((o) => { if ((o as THREE.Mesh).isMesh) dstMeshes.push(o as THREE.Mesh); });

  const teamColor = new THREE.Color(0xff4fd8); // signature neon rose-magenta (matches splash/stage)
  const faceY = spec.head[1] ?? 1.43;
  const allMats: THREE.ShaderMaterial[] = [];
  const faceMats: THREE.ShaderMaterial[] = [];

  dstMeshes.forEach((m, i) => {
    m.frustumCulled = false;
    const sps = slotsMap.get(srcMeshes[i]) ?? [];
    const mats: THREE.ShaderMaterial[] = [];
    const ols: THREE.ShaderMaterial[] = [];
    for (const sp of sps) {
      const sm = createFigureMaterial({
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
      allMats.push(sm);
      mats.push(sm);
      const om = createFigureOutlineMaterial(sp.base, sp.kind, outlineUniforms);
      allMats.push(om);
      ols.push(om);
      if (sp.kind === "face") faceMats.push(sm, om);
    }
    m.material = mats.length === 1 ? mats[0] : mats;
    if (sps.length === 1 && sps[0].kind === "face") return;
    const olMat = ols.length === 1 ? ols[0] : ols;
    const skinned = m as THREE.SkinnedMesh;
    const ol = skinned.isSkinnedMesh ? new THREE.SkinnedMesh(m.geometry, olMat) : new THREE.Mesh(m.geometry, olMat);
    if (skinned.isSkinnedMesh) (ol as THREE.SkinnedMesh).bind(skinned.skeleton, skinned.bindMatrix);
    ol.frustumCulled = false;
    m.add(ol);
  });

  root.add(model);

  const boneMap = new Map<string, THREE.Object3D>();
  const restQuats = new Map<string, THREE.Quaternion>();
  const restPositions = new Map<string, THREE.Vector3>();
  model.traverse((o) => {
    if ((o as THREE.Bone).isBone) {
      boneMap.set(o.name, o);
      restQuats.set(o.name, o.quaternion.clone());
      restPositions.set(o.name, o.position.clone());
    }
  });
  const footBones = ["leftFoot", "rightFoot", "leftToes", "rightToes"].map((n) => boneMap.get(n)).filter(Boolean) as THREE.Object3D[];
  const tailBones = (spec.springChains?.tail?.bones ?? []).slice(0, -1).map((n: string) => boneMap.get(n)).filter(Boolean) as THREE.Object3D[];
  const spinnerBone = boneMap.get("tail_spinner") ?? null;

  root.updateMatrixWorld(true);
  let restFootMinY = Infinity;
  const tmpV = new THREE.Vector3();
  const tmpE = new THREE.Euler();
  for (const fb of footBones) {
    fb.getWorldPosition(tmpV);
    if (tmpV.y < restFootMinY) restFootMinY = tmpV.y;
  }

  const colliders = (spec.colliders ?? [])
    .map(([bn, off, rad]: [string, number[], number]) => {
      const b = boneMap.get(bn);
      return b ? { bone: b, offset: new THREE.Vector3().fromArray(off), radius: rad } : null;
    })
    .filter(Boolean);

  const springs: SpringChain[] = [];
  for (const ch of Object.values(spec.springChains ?? {}) as any[]) {
    const bs = ch.bones.map((n: string) => boneMap.get(n)).filter(Boolean);
    if (bs.length === ch.bones.length) springs.push(new SpringChain(bs, ch, colliders as any));
  }
  const helpers: [THREE.Object3D, THREE.Object3D][] = [];
  for (const hb of spec.helpers ?? []) {
    const h = boneMap.get(hb);
    const j = boneMap.get(hb.slice(0, -4));
    if (h && j) helpers.push([h, j]);
  }

  const mixer = new THREE.AnimationMixer(model);
  const clipMap = new Map<string, THREE.AnimationClip>();
  for (const cl of gltf.animations) clipMap.set(cl.name, cl);
  let activeAction: THREE.AnimationAction | null = null;
  let spinAng = 0;

  function setExpr(expr: "smirk" | "focus" | "happy" | "startled") {
    const [ox, oy] = FACE_EXPR_UV_OFFSET[expr];
    for (const fm of faceMats) (fm.uniforms.exprOffset.value as THREE.Vector2).set(ox, oy);
  }

  function setTeamColor(hex: number) {
    for (const m of allMats) {
      if (m.uniforms.teamColor) (m.uniforms.teamColor.value as THREE.Color).setHex(hex);
    }
  }

  function resetToRest() {
    if (activeAction) { activeAction.stop(); activeAction = null; }
    for (const [name, rq] of restQuats) {
      const b = boneMap.get(name);
      if (b) {
        b.quaternion.copy(rq);
        const rp = restPositions.get(name);
        if (rp) b.position.copy(rp);
      }
    }
    model.position.y = 0;
  }

  function applyStagePoseAt(t: number, spinRad = 0) {
    resetToRest();
    const evaluated = evaluateStagePose("sudo", t)!;
    for (const [name, [rx, ry, rz]] of Object.entries(evaluated.bones)) {
      const b = boneMap.get(name);
      if (!b) continue;
      tmpE.set(rx, ry, rz, "XYZ");
      b.quaternion.setFromEuler(tmpE);
    }
    const [lf, rf] = evaluated.fingers;
    const lfb = boneMap.get("leftFingers");
    if (lfb) { tmpE.set(0, 0, -lf, "XYZ"); lfb.quaternion.setFromEuler(tmpE); }
    const rfb = boneMap.get("rightFingers");
    if (rfb) { tmpE.set(0, 0, rf, "XYZ"); rfb.quaternion.setFromEuler(tmpE); }
    if (evaluated.tailCurve) {
      for (let i = 0; i < Math.min(tailBones.length, evaluated.tailCurve.length); i++) {
        const [ay, ax] = evaluated.tailCurve[i];
        tmpE.set(ax, ay, 0, "YXZ");
        tailBones[i].quaternion.setFromEuler(tmpE);
      }
    }
    for (const [h, j] of helpers) h.quaternion.identity().slerp(j.quaternion, 0.5);
    if (spinnerBone) spinnerBone.quaternion.setFromAxisAngle(SPINNER_AXIS, spinRad);
    // Ground feet cleanly
    model.position.y = 0;
    root.updateMatrixWorld(true);
    let minY = Infinity;
    for (const fb of footBones) { fb.getWorldPosition(tmpV); if (tmpV.y < minY) minY = tmpV.y; }
    if (Number.isFinite(minY)) model.position.y = restFootMinY - minY;
    root.updateMatrixWorld(true);
    for (const s of springs) { s.afterMixer(); s.reset(); }
  }

  function playClip(name: string, timeSec: number, dt = 1/30, resetSprings = false, spinRate = 4.0) {
    const cl = clipMap.get(name);
    if (!cl) throw new Error("Missing clip: " + name);
    for (const s of springs) s.beforeMixer();
    if (!activeAction || activeAction.getClip() !== cl) {
      mixer.stopAllAction();
      activeAction = mixer.clipAction(cl);
      activeAction.reset();
      activeAction.play();
    }
    mixer.setTime(timeSec);
    model.position.y = 0;
    for (const s of springs) s.afterMixer();
    for (const [h, j] of helpers) h.quaternion.identity().slerp(j.quaternion, 0.5);
    spinAng = (spinAng + dt * spinRate) % (Math.PI * 2);
    if (spinnerBone) spinnerBone.quaternion.setFromAxisAngle(SPINNER_AXIS, spinAng);
    root.updateMatrixWorld(true);
    if (resetSprings) {
      for (const s of springs) s.reset();
    } else {
      for (const s of springs) s.step(Math.min(dt, 1/30));
    }
  }

  function setView(w: number, h: number, fov: number, camPos: [number,number,number], lookAt: [number,number,number], outlineW = 1.0, showFloor = true) {
    if (canvas.width !== w || canvas.height !== h) {
      renderer.setSize(w, h, false);
    }
    outlineUniforms.resolution.value.set(w, h);
    outlineUniforms.widthPx.value = outlineW;
    camera.fov = fov;
    camera.aspect = w / h;
    camera.position.set(camPos[0], camPos[1], camPos[2]);
    camera.lookAt(lookAt[0], lookAt[1], lookAt[2]);
    camera.updateProjectionMatrix();
    floorMesh.visible = showFloor;
    shadowDisc.visible = showFloor;
    ringMesh.visible = showFloor;
  }

  function renderFrame() {
    renderer.render(scene, camera);
  }

  const ortho = new THREE.OrthographicCamera(-2.02, 2.02, 1.52, -1.52, 0.01, 16);
  let previous: THREE.AnimationAction | null = null;
  let blendAge=0;
  let initialized=false;
  const target=new THREE.WebGLRenderTarget(1,1,{samples:4});
  target.texture.colorSpace=THREE.SRGBColorSpace;
  const readback=document.createElement("canvas");
  const ctx=readback.getContext("2d")!;
  let pixels=new Uint8Array(0);
  let result: ImageData;

  function filmFrame(clip: string, t: number, shot: string, four: boolean, seek=false, clipTime=t, track=false) {
    const dt=1/300;
    for (const s of springs) s.beforeMixer();
    const next=mixer.clipAction(clipMap.get(clip)!);
    if (next!==activeAction) {
      if (previous) previous.stop();
      previous=activeAction;
      activeAction=next;
      next.reset().setLoop(THREE.LoopOnce,1).play();
      next.clampWhenFinished=true;
      blendAge=0;
    }
    blendAge+=dt;
    const blend=previous ? Math.min(1,blendAge/.115) : 1;
    if (previous) {
      previous.time=Math.min(previous.getClip().duration,previous.time+dt);
      previous.setEffectiveWeight(1-blend);
      if (blend===1) { previous.stop(); previous=null; }
    }
    next.enabled=true;
    next.paused=false;
    const isLoopClip = clip==="idle" || clip==="run" || clip==="channel" || clip==="stun" || clip==="uplink";
    next.time=isLoopClip ? clipTime%next.getClip().duration : Math.min(clipTime,next.getClip().duration);
    next.setEffectiveWeight(blend);
    mixer.update(0);
    for (const s of springs) s.afterMixer();
    for (const [h,j] of helpers) h.quaternion.identity().slerp(j.quaternion,.5);
    for (const s of springs) { if (!initialized || seek) s.reset(); s.step(dt); }
    initialized=true;
    spinAng+=dt*(clip.includes("uplink") ? 9.5 : 3.5);
    if (spinnerBone) spinnerBone.quaternion.setFromAxisAngle(SPINNER_AXIS,spinAng);
    const expr = shot==="bust" ? (["smirk","focus","happy","startled"] as const)[Math.min(3,Math.floor(t/.8))]
      : clip==="hit" ? "startled" : (clip==="idle" || clip==="uplink" || clip==="uplink_arrive") ? "smirk" : "focus";
    setExpr(expr);
    const W=1280;
    const H=960;
    const outlineW = four ? 0.85 : 1.55;
    if(track) {
      const a=shot==="orbit" ? t*Math.PI/2 : shot==="bust" ? .06 : -.19;
      const d=shot==="bust" ? 2.24 : 5.38;
      const y=shot==="bust" ? 1.38 : 1.06;
      const result=[];
      for(let i=0;i<(four?4:1);i++) {
        const lens=four ? ortho : camera;
        if(four){
          const angle=-i*Math.PI/2;
          lens.position.set(4*Math.sin(angle),1.16,4*Math.cos(angle));lens.lookAt(0,1.16,0);
        }else{
          setView(W,H,30,[d*Math.sin(a),y+.08,d*Math.cos(a)],[0,y,0],outlineW,true);
        }
        lens.updateMatrixWorld();
        const point=(name:string)=>{
          const v=boneMap.get(name)!.getWorldPosition(new THREE.Vector3()).project(lens);
          return [Math.round((v.x+1)*.5*(four?W/2:W)),Math.round((1-v.y)*.5*(four?H/2:H))];
        };
        result.push([...point("spring_tail_end"),...point("head"),...point("hips")]);
      }
      return result;
    }
    if (canvas.width!==W || canvas.height!==H) renderer.setSize(W,H,false);
    if(target.width!==W || target.height!==H) {
      target.setSize(W,H);
      readback.width=W; readback.height=H;
      pixels=new Uint8Array(W*H*4);
      result=ctx.createImageData(W,H);
    }
    renderer.setRenderTarget(target);
    outlineUniforms.widthPx.value=outlineW;
    if (four) {
      renderer.setScissorTest(true);
      outlineUniforms.resolution.value.set(W/2,H/2);
      for (let i=0;i<4;i++) {
        const a=-i*Math.PI/2;
        const x=(i%2)*W/2, y=(i<2?1:0)*H/2;
        renderer.setViewport(x,y,W/2,H/2);
        renderer.setScissor(x,y,W/2,H/2);
        ortho.position.set(4*Math.sin(a),1.16,4*Math.cos(a));
        ortho.lookAt(0,1.16,0);
        renderer.render(scene,ortho);
      }
      renderer.setScissorTest(false);
    } else {
      const a=shot==="orbit" ? t*Math.PI/2 : shot==="bust" ? .06 : -.19;
      const d=shot==="bust" ? 2.24 : 5.38;
      const y=shot==="bust" ? 1.38 : 1.06;
      setView(W,H,30,[d*Math.sin(a),y+.08,d*Math.cos(a)],[0,y,0],outlineW,true);
      renderer.setViewport(0,0,W,H);
      renderer.render(scene,camera);
    }
    renderer.setRenderTarget(null);
    renderer.readRenderTargetPixels(target,0,0,W,H,pixels);
    for(let y=0;y<H;y++) result.data.set(pixels.subarray(y*W*4,(y+1)*W*4),(H-1-y)*W*4);
    ctx.putImageData(result,0,0);
    // Clean, minimal studio overlay label so every clip/expression/quadrant is self-documenting.
    ctx.save();
    ctx.font="600 18px ui-monospace, SFMono-Regular, Menlo, monospace";
    const title = four ? ("4-SIDE ORTHO  |  " + clip + "  |  t=" + t.toFixed(2) + "s") : ("SUDO v8  |  " + (shot==="bust" ? ("bust · " + expr) : shot==="orbit" ? "360° orbit" : clip));
    const tw = ctx.measureText(title).width;
    ctx.fillStyle="rgba(16, 20, 32, 0.72)";
    ctx.fillRect(14, 14, tw + 22, 30);
    ctx.fillStyle="#f4f6fc";
    ctx.fillText(title, 25, 35);
    if (four) {
      const qLabels = [["FRONT", 16, H/2 - 12], ["RIGHT", W/2 + 16, H/2 - 12], ["BACK", 16, H - 12], ["LEFT", W/2 + 16, H - 12]] as const;
      ctx.font="600 14px ui-monospace, SFMono-Regular, Menlo, monospace";
      ctx.fillStyle="rgba(244, 246, 252, 0.78)";
      for (const [ql, qx, qy] of qLabels) ctx.fillText(ql, qx, qy);
    }
    ctx.restore();
    return readback.toDataURL("image/jpeg",.94).split(",")[1];
  }

  const restHips=boneMap.get("hips")!.position.clone();
  const restTablet=boneMap.get("tablet")?.position.clone() ?? new THREE.Vector3();
  function rigSamples(clip: string) {
    const names=[...boneMap.keys()];
    const duration=clipMap.get(clip)!.duration;
    const frames=[];
    const tabletPos=[];
    resetToRest();
    mixer.stopAllAction();
    const action=mixer.clipAction(clipMap.get(clip)!);
    action.setLoop(THREE.LoopOnce,1); action.clampWhenFinished=true;
    spinAng=0;
    for(let f=0; f<=Math.round(duration*60); f++){
      playClip(clip,Math.min(f/60,duration),1/60,f===0,clip.startsWith("uplink")?9.5:3.5);
      const hips=boneMap.get("hips")!.position.clone().sub(restHips).toArray();
      const tabB=boneMap.get("tablet");
      tabletPos.push(tabB ? tabB.position.clone().sub(restTablet).toArray() : [0,0,0]);
      frames.push([...hips,...names.flatMap(n=>boneMap.get(n)!.quaternion.toArray())]);
    }
    return {names,frames,tabletPos};
  }

  (window as any).__STUDIO = {
    rigSamples,
    durations: Object.fromEntries([...clipMap].map(([k,v])=>[k,v.duration])),
    filmFrame,
    clips: [...clipMap.keys()],
    meshCount: dstMeshes.length,
    faceMatCount: faceMats.length, glInfo: (() => { const g = renderer.getContext(); return { lost: g.isContextLost(), err: g.getError(), ren: g.getParameter(g.RENDERER), ver: g.getParameter(g.VERSION) }; })(),
    bonePos: (name: string) => {
      const b = boneMap.get(name);
      if (!b) return null;
      const v = new THREE.Vector3();
      b.getWorldPosition(v);
      return [v.x, v.y, v.z];
    },
    spinnerFaceCam: () => {
      if (!spinnerBone) return null;
      const pos = new THREE.Vector3();
      const q = new THREE.Quaternion();
      spinnerBone.getWorldPosition(pos);
      spinnerBone.getWorldQuaternion(q);
      // Glowing 8-spoke emitter face points along +SPINNER_AXIS in bone space
      const fwd = SPINNER_AXIS.clone().applyQuaternion(q).normalize();
      const up = new THREE.Vector3(0, 1, 0);
      const side = new THREE.Vector3().crossVectors(up, fwd);
      if (side.lengthSq() < 1e-4) side.set(1, 0, 0);
      side.normalize();
      // Slight 18-deg hero angle onto the glowing 8-spoke face so rim + glowing face BOTH read clearly!
      const cam = pos.clone().addScaledVector(fwd, 0.44).addScaledVector(side, 0.14).addScaledVector(up, 0.05);
      return { cam: [cam.x, cam.y, cam.z], look: [pos.x, pos.y, pos.z] };
    },
    skirtSheetFrame: (clip: string, timeSec: number, side: "front" | "back" | "side", resetSprings = false) => {
      playClip(clip, timeSec, 1 / 60, resetSprings, clip.startsWith("uplink") ? 9.5 : 3.5);
      const hp = boneMap.get("hips")!.getWorldPosition(new THREE.Vector3());
      const W = 400, H = 400;
      const camPos: [number, number, number] =
        side === "front"
          ? [hp.x + 0.08, hp.y - 0.14, hp.z + 1.98]
          : side === "back"
            ? [hp.x - 0.08, hp.y - 0.14, hp.z - 1.98]
            : [hp.x - 1.98, hp.y - 0.14, hp.z + 0.12];
      setView(W, H, 26, camPos, [hp.x, hp.y - 0.16, hp.z], 1.4, true);
      renderer.render(scene, camera);
      const gl = renderer.getContext();
      gl.finish();
      return canvas.toDataURL("image/jpeg", 0.92).split(",")[1];
    },
    setExpr,
    setTeamColor,
    applyStagePoseAt,
    playClip,
    setView,
    renderFrame,
    captureDataUrl: () => {
      renderer.render(scene, camera);
      const gl = renderer.getContext();
      gl.flush();
      renderer.render(scene, camera);
      gl.finish();
      return canvas.toDataURL("image/png");
    },
  };
  (window as any).__STUDIO_READY = true;
}

boot().catch((e) => { console.error(e); (window as any).__STUDIO_ERROR = String(e); });
`;

async function saveShot(tab: Tab, outPath: string): Promise<void> {
  const dataUrl = await tab.eval<string>("window.__STUDIO.captureDataUrl()");
  const b64 = dataUrl.slice(dataUrl.indexOf(",") + 1);
  writeFileSync(outPath, Buffer.from(b64, "base64"));
  console.log(`  saved ${relative(repo, outPath)}`);
}

let chromePid: number | undefined;
let tmpDir: string | undefined;
function cleanup(): void {
  if (chromePid) {
    try { process.kill(-chromePid, "SIGKILL"); } catch {}
  }
  if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
}
for (const sig of ["SIGINT", "SIGTERM"] as const) process.on(sig, () => (cleanup(), process.exit(130)));

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), "sudo-v2-studio-"));

  const vite = await createServer({
    root: clientDir,
    logLevel: "error",
    server: { port: 0, host: "127.0.0.1", fs: { allow: [repo] } },
    plugins: [
      {
        name: "sudo-v2-studio-virtual",
        configureServer(srv) {
          srv.middlewares.use((req, res, next) => {
            if (req.url === "/sudo-studio.html") {
              res.setHeader("Content-Type", "text/html");
              res.end(STUDIO_HTML);
              return;
            }
            next();
          });
        },
        resolveId(id) {
          if (id === "/@sudo-studio-entry.ts") return id;
          return null;
        },
        load(id) {
          if (id === "/@sudo-studio-entry.ts") return STUDIO_ENTRY;
          return null;
        },
      },
    ],
  });

  let chrome: ChildProcess | null = null;
  try {
    await vite.listen();
    const addr = vite.httpServer?.address();
    const port = typeof addr === "object" && addr ? addr.port : 5173;
    const url = `http://127.0.0.1:${port}/sudo-studio.html`;

const BACKEND = process.env.SUDO_ANGLE ?? "gl"; // "gl" (hardware OpenGL/EGL, rock-solid) | "vulkan" | "swiftshader"
const gpuArgs =
  BACKEND === "swiftshader"
    ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
    : BACKEND === "vulkan"
      ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
      : ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"];
    const launched = await launchChrome(join(tmpDir, "profile"), "1280,1536", [
      "--hide-scrollbars",
      ...gpuArgs,
    ]);
    chrome = launched.chrome;
    chromePid = chrome.pid;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Runtime.enable");
    await tab.send("Page.enable");
    tab.on((method, params) => {
      if (method === "Runtime.exceptionThrown") {
        console.error("PAGE EXCEPTION:", JSON.stringify(params));
      } else if (method === "Runtime.consoleAPICalled" && (params.type === "error" || params.type === "warning")) {
        const args = (params.args as { value?: string; description?: string }[] | undefined) ?? [];
        console.error(`PAGE ${params.type}:`, args.map((a) => a.value ?? a.description ?? "").join(" "));
      }
    });
    await tab.send("Page.navigate", { url });
    await tab.waitFor("window.__STUDIO_READY || window.__STUDIO_ERROR", "studio boot", 45000);
    const err = await tab.eval<string | null>("window.__STUDIO_ERROR ?? null");
    if (err) throw new Error(`Studio boot failed: ${err}`);
    if (process.argv.includes("--v4-rig")) {
      const result: Record<string, unknown> = {};
      const clips = await tab.eval<string[]>("window.__STUDIO.clips");
      for (const clip of clips) {
        result[clip] = await tab.eval(`window.__STUDIO.rigSamples(${JSON.stringify(clip)})`);
      }
      writeFileSync(join(OUT,"runtime-poses.json"),JSON.stringify(result));
      return 0;
    }
    if (process.argv.includes("--v4-fit")) {
      for (const [label,t,shot] of [["front",0,"orbit"],["side",1,"orbit"],["back",2,"orbit"],["face",0,"bust"]] as const) {
        const jpg=await tab.eval<string>(`window.__STUDIO.filmFrame("idle",${t},"${shot}",false,true)`);
        writeFileSync(join(OUT,`${label}.jpg`),Buffer.from(jpg,"base64"));
      }
      return 0;
    }
    if (process.argv.includes("--v4-close") || process.argv.includes("--v4-four")) {
      await recordStageFilm(tab, OUT, process.argv.includes("--v4-four"));
      return 0;
    }
    if (process.argv.includes("--v7-skirt-sheets") || process.argv.includes("--v8-skirt-sheets")) {
      const clips = await tab.eval<Record<string, number>>("window.__STUDIO.durations");
      const clipNames = Object.keys(clips).sort();
      const rawDir = join(OUT, "skirt_frames");
      mkdirSync(rawDir, { recursive: true });
      for (const cn of clipNames) {
        const dur = clips[cn];
        const nSteps = 8;
        const cDir = join(rawDir, cn);
        mkdirSync(cDir, { recursive: true });
        for (const side of ["front", "back", "side"] as const) {
          for (let i = 0; i < nSteps; i++) {
            const t = (i / (nSteps - 1)) * Math.max(0.05, dur - 0.01);
            const b64 = await tab.eval<string>(`window.__STUDIO.skirtSheetFrame(${JSON.stringify(cn)}, ${t.toFixed(4)}, ${JSON.stringify(side)}, ${i === 0})`);
            writeFileSync(join(cDir, `${side}_${String(i).padStart(2, "0")}.jpg`), Buffer.from(b64, "base64"));
          }
        }
        console.log(`  skirt frames captured (front+back+side): ${cn} (${dur.toFixed(2)}s)`);
      }
      return 0;
    }

    const info = await tab.eval<Record<string, any>>("({ clips: window.__STUDIO.clips, meshes: window.__STUDIO.meshCount, faceMats: window.__STUDIO.faceMatCount, gl: window.__STUDIO.glInfo })");
    console.log("STUDIO READY:", JSON.stringify(info));
    if (info.gl?.lost) throw new Error(`WebGL context lost immediately on backend=${BACKEND}!`);

    // 1. Exact Splash Image Crop (3:4 aspect = 1152x1536, mid-thigh to cleanly above BOTH cat ears!)
    await tab.eval(`(() => {
      const S = window.__STUDIO;
      S.setTeamColor(0xf4f7ff);
      S.setExpr("smirk");
      S.applyStagePoseAt(0.0, 0.35);
      S.setView(1152, 1536, 23, [-0.30, 1.22, 3.28], [0.05, 1.18, 0.0], 2.2, false);
    })()`);
    await saveShot(tab, join(OUT, "hero_splash_crop_white_led.png"));

    await tab.eval(`(() => {
      const S = window.__STUDIO;
      S.setTeamColor(0xff4fd8);
      S.setExpr("smirk");
      S.applyStagePoseAt(0.0, 0.35);
      S.setView(1152, 1536, 23, [-0.30, 1.22, 3.28], [0.05, 1.18, 0.0], 2.2, false);
    })()`);
    await saveShot(tab, join(OUT, "hero_splash_crop_team.png"));

    // 2. Full-Body Hero Stills (Front, 3/4, Back, Left) at 1080x1440 (generous margin around full 1.80m tail & cat ears!)
    for (const [nm, camPos, look] of [
      ["hero_full_front", [-0.15, 1.00, 5.45], [0.10, 0.96, 0.0]],
      ["hero_full_3q", [2.45, 1.06, 4.95], [0.08, 0.96, 0.0]],
      ["hero_full_back", [0.25, 1.00, -5.45], [-0.10, 0.96, 0.0]],
      ["hero_full_left", [6.15, 1.00, 0.55], [0.0, 0.96, -0.22]],
    ] as const) {
      await tab.eval(`window.__STUDIO.setView(1080, 1440, 24, ${JSON.stringify(camPos)}, ${JSON.stringify(look)}, 2.0, true)`);
      await saveShot(tab, join(OUT, `${nm}.png`));
    }

    // 3. All 4 Live WebGL Facial Expressions (640x640 tight portrait!)
    await tab.eval(`window.__STUDIO.applyStagePoseAt(0.0, 0.35)`);
    await tab.eval(`window.__STUDIO.setView(640, 640, 22, [-0.14, 1.50, 1.02], [-0.01, 1.46, 0.0], 1.7, false)`);
    for (const ex of ["smirk", "focus", "happy", "startled"] as const) {
      await tab.eval(`window.__STUDIO.setExpr(${JSON.stringify(ex)})`);
      await saveShot(tab, join(OUT, `expr_${ex}.png`));
    }
    await tab.eval(`window.__STUDIO.setExpr("smirk")`);

    // 4. Close-up Hero Parts Inspection (640x640 each! Live bone targeting for hand & glowing 8-spoke spinner face!)
    const rh = (await tab.eval<[number, number, number] | null>(`window.__STUDIO.bonePos("rightHand")`)) ?? [-0.26, 0.96, 0.08];
    const spFace = (await tab.eval<{ cam: [number, number, number]; look: [number, number, number] } | null>(`window.__STUDIO.spinnerFaceCam()`)) ?? {
      cam: [-0.20, 1.44, 0.68],
      look: [-0.34, 1.38, 0.14],
    };
    const partViews: [string, [number,number,number], [number,number,number], number][] = [
      ["part_headset",     [0.48, 1.56, 0.84], [0.00, 1.50, -0.02], 24],
      ["part_torso",       [-0.10, 1.14, 1.06], [0.02, 1.12, -0.02], 24],
      ["part_hand_right",  [rh[0] - 0.34, rh[1] + 0.04, rh[2] + 0.56], [rh[0] - 0.02, rh[1] - 0.03, rh[2] + 0.02], 24],
      ["part_tablet",      [0.78, 0.88, 0.42], [0.22, 0.84, 0.00], 24],
      ["part_shoes",       [0.38, 0.36, 1.28], [0.00, 0.30, 0.00], 24],
      ["part_tail_spinner", spFace.cam, spFace.look, 24],
    ];
    for (const [nm, cp, lk, fv] of partViews) {
      await tab.eval(`window.__STUDIO.setView(640, 640, ${fv}, ${JSON.stringify(cp)}, ${JSON.stringify(lk)}, 1.7, true)`);
      await saveShot(tab, join(OUT, `${nm}.png`));
    }

    // 5. Close-Camera 30 FPS Hero Showcase Video + 1/10th-speed Motion Copy + 4-Side Collision Check!
    if (!SKIP_VIDEO) {
      console.log("Rendering close-camera showcase video frames...");
      const framesDir = join(tmpDir, "frames");
      const motionDir = join(tmpDir, "motion_frames");
      mkdirSync(framesDir, { recursive: true });
      mkdirSync(motionDir, { recursive: true });
      let fIdx = 0;
      let mIdx = 0;
      const snap = async (alsoMotion = false) => {
        const dataUrl = await tab.eval<string>("window.__STUDIO.captureDataUrl()");
        const buf = Buffer.from(dataUrl.slice(dataUrl.indexOf(",") + 1), "base64");
        writeFileSync(join(framesDir, `f${String(fIdx++).padStart(5, "0")}.png`), buf);
        if (alsoMotion) writeFileSync(join(motionDir, `m${String(mIdx++).padStart(5, "0")}.png`), buf);
      };

      const dt = 1 / 30;
      // Segment A (0:00..0:03 = 90 frames): Hero Stage Pose 360 orbit starting crisp Front-3/4 -> Side -> Back -> Front!
      for (let i = 0; i < 90; i++) {
        const t = i * dt;
        const ang = -0.20 + (i / 90) * Math.PI * 2;
        const cx = Math.sin(ang) * 4.05;
        const cz = Math.cos(ang) * 4.05;
        const expr = i >= 12 && i <= 15 ? "happy" : "smirk";
        await tab.eval(`(() => {
          const S = window.__STUDIO;
          S.setExpr(${JSON.stringify(expr)});
          S.applyStagePoseAt(${t.toFixed(4)}, ${(t * 3.5).toFixed(4)});
          S.setView(1280, 960, 25, [${cx.toFixed(3)}, 1.00, ${cz.toFixed(3)}], [0.0, 0.89, 0.0], 2.1, true);
        })()`);
        await snap(false);
      }

      // Segment B (0:03..0:07.4 = 132 frames): Bust Close-Up Live Expression Showcase (all 4 atlas faces on whole seconds!)
      const exprBeats: ["smirk" | "focus" | "happy" | "startled", number][] = [
        ["smirk", 33],
        ["focus", 33],
        ["happy", 33],
        ["startled", 33],
      ];
      let eT = 0;
      for (const [ex, nf] of exprBeats) {
        for (let i = 0; i < nf; i++) {
          eT += dt;
          await tab.eval(`(() => {
            const S = window.__STUDIO;
            S.setExpr(${JSON.stringify(ex)});
            S.applyStagePoseAt(${eT.toFixed(4)}, ${(eT * 4.5).toFixed(4)});
            S.setView(1280, 960, 22, [-0.18, 1.44, 1.55], [0.02, 1.38, 0.0], 1.9, false);
          })()`);
          await snap(false);
        }
      }

      // Segment C (0:06..0:07.5 = 45 frames): 60 FPS Contrapposto Living Idle (hero 3/4 view)
      await tab.eval(`window.__STUDIO.setView(1280, 960, 26, [1.45, 1.10, 3.85], [0.02, 0.90, 0.06], 2.1, true)`);
      for (let i = 0; i < 45; i++) {
        const t = i * dt;
        const expr = i >= 18 && i <= 23 ? "happy" : "smirk";
        await tab.eval(`window.__STUDIO.setExpr(${JSON.stringify(expr)}); window.__STUDIO.playClip("idle", ${t.toFixed(4)}, ${dt}, ${i === 0}, 3.6);`);
        await snap(false);
      }

      // Segment D (0:07.5..0:09.6 = 62 frames): 3-Hit Alternating Ranged Combo Chain (captured for 1/10x slow too!)
      await tab.eval(`window.__STUDIO.setExpr("focus")`);
      for (const [cl, dur] of [["attack_ranged", 0.667], ["attack_ranged_2", 0.667], ["attack_ranged_3", 0.733]] as const) {
        const nf = Math.round(dur * 30);
        for (let i = 0; i < nf; i++) {
          await tab.eval(`window.__STUDIO.playClip(${JSON.stringify(cl)}, ${(i * dt).toFixed(4)}, ${dt}, ${i === 0}, 14.0);`);
          await snap(true);
        }
      }

      // Segment E (0:09.6..0:11.3 = 50 frames): Signature Casts (`cast_line`, `cast_cone`) + `hit` flinch (`startled`)
      for (const [cl, dur, ex, sr] of [
        ["cast_line", 0.833, "focus", 14.0],
        ["cast_cone", 0.833, "focus", 14.0],
        ["hit", 0.433, "startled", 6.0],
        ["uplink", 1.600, "happy", 10.5],
      ] as const) {
        await tab.eval(`window.__STUDIO.setExpr(${JSON.stringify(ex)})`);
        const nf = Math.round(dur * 30);
        for (let i = 0; i < nf; i++) {
          await tab.eval(`window.__STUDIO.playClip(${JSON.stringify(cl)}, ${(i * dt).toFixed(4)}, ${dt}, ${i === 0}, ${sr});`);
          await snap(cl !== "uplink" || i < 24);
        }
      }

      const outMp4 = join(OUT, "sudo_close_showcase.mp4");
      const ff = spawnSync("ffmpeg", [
        "-y", "-loglevel", "error",
        "-framerate", "30",
        "-i", join(framesDir, "f%05d.png"),
        "-c:v", "libx264", "-preset", "medium", "-crf", "17", "-pix_fmt", "yuv420p", "-movflags", "+faststart",
        outMp4,
      ], { encoding: "utf8" });
      if (ff.status !== 0) throw new Error(`ffmpeg failed: ${ff.stderr}`);
      console.log(`  encoded ${relative(repo, outMp4)} (${fIdx} frames, ${(fIdx / 30).toFixed(2)}s)`);

      // 1/10th-speed slowed copy of the combat/cast/uplink motion segment (every 3rd frame of 30fps seen at 1fps!)
      const outSlow = join(OUT, "sudo_close_showcase_slow10x.mp4");
      const ffSlow = spawnSync("ffmpeg", [
        "-y", "-loglevel", "error",
        "-framerate", "3",
        "-i", join(motionDir, "m%05d.png"),
        "-vf", "fps=30",
        "-c:v", "libx264", "-preset", "medium", "-crf", "18", "-pix_fmt", "yuv420p", "-movflags", "+faststart",
        outSlow,
      ], { encoding: "utf8" });
      if (ffSlow.status !== 0) throw new Error(`ffmpeg slow10x failed: ${ffSlow.stderr}`);
      console.log(`  encoded ${relative(repo, outSlow)} (${mIdx} src frames -> ${(mIdx / 3).toFixed(1)}s @ 0.1x)`);

      // 6. 4-Side Simultaneous Collision-Audit Video (Front | Right | Back | Left of attack_ranged, attack_ranged_2, cast_line, cast_cone)!
      const quadViews: [number, number, number][] = [
        [ 0.00, 1.05,  3.85], // Front
        [-3.85, 1.05,  0.00], // Right side (tail side!)
        [ 0.00, 1.05, -3.85], // Back
        [ 3.85, 1.05,  0.00], // Left side
      ];
      const qDirs = [0, 1, 2, 3].map((k) => { const d = join(tmpDir!, `q${k}`); mkdirSync(d, { recursive: true }); return d; });
      let qIdx = 0;
      await tab.eval(`window.__STUDIO.setExpr("focus")`);
      for (const [cl, dur] of [["attack_ranged", 0.667], ["attack_ranged_2", 0.667], ["cast_line", 0.833], ["cast_cone", 0.833]] as const) {
        // Sample at 10 fps (every 3rd frame of 30fps) so 1-second video frames inspect every 0.1s of each attack!
        const nf = Math.round(dur * 10);
        for (let i = 0; i < nf; i++) {
          await tab.eval(`window.__STUDIO.playClip(${JSON.stringify(cl)}, ${(i * 0.1).toFixed(4)}, 0.1, ${i === 0}, 14.0);`);
          for (let vi = 0; vi < 4; vi++) {
            const cp = quadViews[vi];
            await tab.eval(`window.__STUDIO.setView(640, 480, 26, ${JSON.stringify(cp)}, [0.0, 0.96, 0.0], 2.0, true)`);
            const dataUrl = await tab.eval<string>("window.__STUDIO.captureDataUrl()");
            writeFileSync(join(qDirs[vi], `q${String(qIdx).padStart(4, "0")}.png`), Buffer.from(dataUrl.slice(dataUrl.indexOf(",") + 1), "base64"));
          }
          qIdx++;
        }
      }
      const outQuad = join(OUT, "sudo_4side_collision_slow10x.mp4");
      const ffQ = spawnSync("ffmpeg", [
        "-y", "-loglevel", "error",
        "-framerate", "1", "-i", join(qDirs[0], "q%04d.png"),
        "-framerate", "1", "-i", join(qDirs[1], "q%04d.png"),
        "-framerate", "1", "-i", join(qDirs[2], "q%04d.png"),
        "-framerate", "1", "-i", join(qDirs[3], "q%04d.png"),
        "-filter_complex", "[0:v][1:v]hstack=inputs=2[top];[2:v][3:v]hstack=inputs=2[bot];[top][bot]vstack=inputs=2,fps=10[v]",
        "-map", "[v]", "-c:v", "libx264", "-preset", "medium", "-crf", "18", "-pix_fmt", "yuv420p", "-movflags", "+faststart",
        outQuad,
      ], { encoding: "utf8" });
      if (ffQ.status !== 0) throw new Error(`ffmpeg 4side failed: ${ffQ.stderr}`);
      console.log(`  encoded ${relative(repo, outQuad)} (${qIdx} steps = ${qIdx}s 4-side collision audit @ 0.1x)`);
    }

    return 0;
  } finally {
    await vite.close().catch(() => {});
    if (chrome && chrome.exitCode === null) cleanup();
    else if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
  }
}

main().then((c) => process.exit(c)).catch((e) => { console.error(e); cleanup(); process.exit(1); });
