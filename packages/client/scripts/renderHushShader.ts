// Headless WebGL real-game-shader inspector for HUSH.
// Renders any HUSH GLB using the exact production `figureShader.ts` + `toon.ts` + outlines:
//   - `hush_four_sides.png` + individual `four_side_{front,right,back,left,3q,bust,team_b_lime}.png`
//   - `--clips`: 4-side orthographic contact sheets across all key animation clips
//   - `--compare <glbA> <glbB> <labelA> <labelB> <outPng>`: match-camera + close comparison of two GLBs
//
// Usage:
//   HUSH_SHADER_OUT=tmp/remote-out/hush-shader npx tsx packages/client/scripts/renderHushShader.ts [glbPath] [--clips]
import type { ChildProcess } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { createServer } from "vite";
import { launchChrome, Tab } from "./cdp.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const OUT = process.env.HUSH_SHADER_OUT ?? join(repo, "tmp", "remote-out", "hush-shader");
const ANGLE = process.env.HUSH_ANGLE ?? "gl";

const args = process.argv.slice(2);
const COMPARE_IDX = args.indexOf("--compare");
const DO_CLIPS = args.includes("--clips");
const REST_POSE = args.includes("--rest");
const ASSET_PATH = COMPARE_IDX >= 0
  ? resolve(repo, args[COMPARE_IDX + 1])
  : resolve(repo, args.find((a) => !a.startsWith("-")) ?? "art/models/operatives/hush/hush.glb");
const ASSET_PATH_B = COMPARE_IDX >= 0 ? resolve(repo, args[COMPARE_IDX + 2]) : "";
const LABEL_A = COMPARE_IDX >= 0 ? (args[COMPARE_IDX + 3] ?? "A") : "HUSH";
const LABEL_B = COMPARE_IDX >= 0 ? (args[COMPARE_IDX + 4] ?? "B") : "";
const COMPARE_OUT = COMPARE_IDX >= 0 ? resolve(repo, args[COMPARE_IDX + 5] ?? join(OUT, "compare.png")) : "";

const STUDIO_HTML = `<!doctype html>
<html><head><meta charset="utf-8"/><style>
html,body{margin:0;padding:0;overflow:hidden;background:#222c40;}
canvas{display:block;width:100vw;height:100vh;}
</style></head><body><canvas id="c"></canvas>
<script type="module" src="/@hush-shader-entry.ts"></script>
</body></html>`;

const STUDIO_ENTRY = `
import * as THREE from "three";
import { GLTFLoader } from "three/examples/jsm/loaders/GLTFLoader.js";
import { clone as cloneSkinned } from "three/examples/jsm/utils/SkeletonUtils.js";
import table from "/@fs/${join(repo, "art/models/operatives/operatives_table.json")}";
import {
  createFigureMaterial,
  createFigureOutlineMaterial,
  inferMaterialKind,
  NEUTRAL_ORM_TEX,
  ZERO_LED_TEX,
} from "/src/game/figureShader.ts";
import { blendHeadNormals, ledMaskTexture, smoothedNormals } from "/src/game/toon.ts";

const canvas = document.getElementById("c") as HTMLCanvasElement;
const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, alpha: false, preserveDrawingBuffer: true, powerPreference: "high-performance" });
renderer.setPixelRatio(1);
renderer.setSize(1024, 1024, false);

const scene = new THREE.Scene();
scene.background = new THREE.Color("#222c40");

const floorMesh = new THREE.Mesh(
  new THREE.CircleGeometry(1.75, 64).rotateX(-Math.PI / 2),
  new THREE.MeshBasicMaterial({ color: 0x171f30, transparent: true, opacity: 0.88 }),
);
floorMesh.position.y = -0.002;
scene.add(floorMesh);

const shadowDisc = new THREE.Mesh(
  new THREE.PlaneGeometry(1.45, 1.45).rotateX(-Math.PI / 2),
  new THREE.ShaderMaterial({
    vertexShader: "varying vec2 vUv; void main(){ vUv=uv; gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0); }",
    fragmentShader: "varying vec2 vUv; void main(){ float d=length((vUv-0.5)*2.0); float a=smoothstep(1.0,0.12,d); gl_FragColor=vec4(0.01,0.015,0.03,a*a*0.74); }",
    transparent: true,
    depthWrite: false,
  }),
);
shadowDisc.position.y = 0.001;
scene.add(shadowDisc);

const perspCam = new THREE.PerspectiveCamera(28, 1, 0.05, 80);
const orthoCam = new THREE.OrthographicCamera(-1.45, 1.45, 1.45, -1.45, 0.05, 40);
let activeCam: THREE.Camera = perspCam;

const outlineUniforms = {
  widthPx: { value: 1.9 },
  resolution: { value: new THREE.Vector2(1024, 1024) },
  inkColor: { value: new THREE.Color("#14111a") },
};

const spec = (table as any).figures.hush;
const loader = new GLTFLoader();
const root = new THREE.Group();
scene.add(root);

async function loadStyled(url: string, stageMode = false) {
  const gltf = await loader.loadAsync(url);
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
  let totalTris = 0;
  for (const m of srcMeshes) {
    const rawMats = Array.isArray(m.material) ? m.material : [m.material];
    const geo = m.geometry as THREE.BufferGeometry;
    totalTris += (geo.index?.count ?? geo.getAttribute("position").count) / 3;
    const isBody = m === body;
    const hasHeadSkin = isBody || rawMats.some((rm) => {
      const k = inferMaterialKind(m.name, (rm as THREE.MeshStandardMaterial).name ?? "", false);
      return k === "face" || k === "skin";
    });
    if (!geo.getAttribute("normal")) geo.computeVertexNormals();
    const toonN = smoothedNormals(geo, hasHeadSkin ? 4 : 0);
    if (hasHeadSkin && spec?.head && spec?.headTop && spec?.neck) {
      const hc = new THREE.Vector3().fromArray(spec.head).add(new THREE.Vector3().fromArray(spec.headTop)).multiplyScalar(0.5);
      const hr = (spec.headTop[1] - spec.head[1]) * 0.5;
      blendHeadNormals(m, toonN, { center: hc, radii: new THREE.Vector3(hr * 0.78, hr * 1.05, hr * 0.85), neckY: spec.neck[1] });
    }
    geo.setAttribute("toonNormal", new THREE.BufferAttribute(toonN, 3));
    geo.setAttribute("outlineNormal", new THREE.BufferAttribute(smoothedNormals(geo, hasHeadSkin ? 2 : 2), 3));
    const slotSpecs = [];
    for (const rawMat of rawMats) {
      const mat = rawMat as THREE.MeshStandardMaterial;
      const kind = inferMaterialKind(m.name, mat.name ?? "", isBody);
      const base = (mat.map as THREE.Texture | null) ?? ZERO_LED_TEX;
      base.colorSpace = THREE.SRGBColorSpace;
      base.anisotropy = 4;
      let led = ZERO_LED_TEX;
      if (mat.emissiveMap) {
        const img = mat.emissiveMap.image;
        if (img && img.width > 128) led = ledMaskTexture(img, 1024);
        else {
          led = mat.emissiveMap;
          led.colorSpace = THREE.NoColorSpace;
          led.magFilter = THREE.NearestFilter;
          led.minFilter = THREE.NearestFilter;
          led.generateMipmaps = false;
          led.needsUpdate = true;
        }
      }
      let orm = NEUTRAL_ORM_TEX;
      const ormSrc = mat.roughnessMap ?? mat.metalnessMap ?? mat.aoMap;
      if (ormSrc) { orm = ormSrc; orm.colorSpace = THREE.NoColorSpace; }
      let normal: THREE.Texture | null = null;
      if (mat.normalMap) { normal = mat.normalMap; normal.colorSpace = THREE.NoColorSpace; }
      slotSpecs.push({ base, led, orm, normal, kind, matName: mat.name });
    }
    slotsMap.set(m, slotSpecs);
  }
  const model = cloneSkinned(srcScene);
  const dstMeshes: THREE.Mesh[] = [];
  model.traverse((o) => { if ((o as THREE.Mesh).isMesh) dstMeshes.push(o as THREE.Mesh); });
  const teamColor = new THREE.Color(0xff4fd8);
  const faceY = spec?.head?.[1] ?? 1.88;
  const figMats: THREE.ShaderMaterial[] = [];
  dstMeshes.forEach((m, i) => {
    m.frustumCulled = false;
    const sps = slotsMap.get(srcMeshes[i]) ?? [];
    const mats: THREE.ShaderMaterial[] = [];
    const ols: THREE.ShaderMaterial[] = [];
    for (const sp of sps) {
      const sm = createFigureMaterial({
        baseMap: sp.base, ledMap: sp.led, ormMap: sp.orm, normalMap: sp.normal,
        kind: sp.kind, teamColor, stageMode, faceY, ledCore: 0.52, laneRim: 0,
      });
      figMats.push(sm);
      mats.push(sm);
      const om = createFigureOutlineMaterial(sp.base, sp.kind, outlineUniforms);
      if (sp.matName?.includes("visor_led")) om.uniforms.widthScale.value = 0.0;
      ols.push(om);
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
  const boneMap = new Map<string, THREE.Object3D>();
  model.traverse((o) => { if ((o as THREE.Bone).isBone) boneMap.set(o.name, o); });
  const helpers: [THREE.Object3D, THREE.Object3D][] = [];
  for (const hb of spec?.helpers ?? []) {
    const h = boneMap.get(hb);
    const j = boneMap.get(hb.slice(0, -4));
    if (h && j) helpers.push([h, j]);
  }
  const mixer = new THREE.AnimationMixer(model);
  const clips = new Map<string, THREE.AnimationClip>();
  for (const c of gltf.animations) clips.set(c.name, c);
  return { model, mixer, clips, helpers, figMats, totalTris: Math.round(totalTris), meshNames: dstMeshes.map((d) => d.name) };
}

let current: Awaited<ReturnType<typeof loadStyled>> | null = null;
let activeAction: THREE.AnimationAction | null = null;

(window as any).__hushStudio = {
  async load(url: string, stageMode = false) {
    if (current) root.remove(current.model);
    activeAction = null;
    current = await loadStyled(url, stageMode);
    root.add(current.model);
    root.updateMatrixWorld(true);
    return { clips: [...current.clips.keys()], totalTris: current.totalTris, meshNames: current.meshNames };
  },
  setBg(hex: string, showFloor = true) {
    scene.background = new THREE.Color(hex);
    floorMesh.visible = showFloor;
    shadowDisc.visible = showFloor;
  },
  setTeam(hex: number) {
    if (!current) return;
    for (const m of current.figMats) (m.uniforms.teamColor.value as THREE.Color).setHex(hex);
  },
  play(name: string, timeSec: number) {
    if (!current) return false;
    const cl = current.clips.get(name);
    if (!cl) return false;
    if (!activeAction || activeAction.getClip() !== cl) {
      current.mixer.stopAllAction();
      activeAction = current.mixer.clipAction(cl);
      activeAction.reset();
      activeAction.play();
    }
    current.mixer.setTime(timeSec);
    for (const [h, j] of current.helpers) h.quaternion.identity().slerp(j.quaternion, 0.5);
    root.updateMatrixWorld(true);
    return true;
  },
  restPose() {
    if (!current) return;
    current.mixer.stopAllAction();
    activeAction = null;
    root.updateMatrixWorld(true);
  },
  renderPersp(w: number, h: number, fov: number, camPos: [number, number, number], lookAt: [number, number, number], outlineW = 1.65) {
    renderer.setSize(w, h, false);
    outlineUniforms.resolution.value.set(w, h);
    outlineUniforms.widthPx.value = outlineW;
    perspCam.fov = fov;
    perspCam.aspect = w / h;
    perspCam.position.set(...camPos);
    perspCam.lookAt(...lookAt);
    perspCam.updateProjectionMatrix();
    activeCam = perspCam;
    renderer.render(scene, activeCam);
    return canvas.toDataURL("image/png");
  },
  renderOrtho(w: number, h: number, halfH: number, camPos: [number, number, number], lookAt: [number, number, number], outlineW = 1.15) {
    renderer.setSize(w, h, false);
    outlineUniforms.resolution.value.set(w, h);
    outlineUniforms.widthPx.value = outlineW;
    const aspect = w / h;
    orthoCam.left = -halfH * aspect;
    orthoCam.right = halfH * aspect;
    orthoCam.top = halfH;
    orthoCam.bottom = -halfH;
    orthoCam.position.set(...camPos);
    orthoCam.lookAt(...lookAt);
    orthoCam.updateProjectionMatrix();
    activeCam = orthoCam;
    renderer.render(scene, activeCam);
    return canvas.toDataURL("image/png");
  },
};
(window as any).__hushStudioReady = true;
`;

function saveDataUrl(dataUrl: string, path: string): void {
  const b64 = dataUrl.replace(/^data:image\/png;base64,/, "");
  writeFileSync(path, Buffer.from(b64, "base64"));
}

async function main() {
  mkdirSync(OUT, { recursive: true });
  const tmpDir = mkdtempSync(join(tmpdir(), "hush-shader-"));
  const vite = await createServer({
    root: clientDir,
    server: { port: 0, strictPort: false, fs: { allow: [repo] } },
    logLevel: "error",
    plugins: [{
      name: "hush-shader-studio",
      configureServer(srv) {
        srv.middlewares.use((req, res, next) => {
          if (req.url === "/@hush-shader.html") {
            res.setHeader("Content-Type", "text/html");
            res.end(STUDIO_HTML);
            return;
          }
          next();
        });
      },
      resolveId(id) {
        if (id === "/@hush-shader-entry.ts") return id;
        return null;
      },
      load(id) {
        if (id === "/@hush-shader-entry.ts") return STUDIO_ENTRY;
        return null;
      },
    }],
  });
  await vite.listen();
  const addr = vite.httpServer?.address();
  const port = typeof addr === "object" && addr ? addr.port : 5173;
  const gpuArgs = ANGLE === "swiftshader"
    ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
    : ANGLE === "vulkan"
      ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
      : ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"];

  const composeGrid = async (
    tab: Tab,
    _title: string,
    cols: number,
    cellW: number,
    cellH: number,
    cells: { label: string; dataUrl: string }[],
    outPath: string,
  ): Promise<void> => {
    const dataUrl = await tab.eval<string>(`(async () => {
      const cols = ${cols};
      const cellW = ${cellW};
      const cellH = ${cellH};
      const headerH = 26;
      const cells = ${JSON.stringify(cells)};
      const rows = Math.ceil(cells.length / cols);
      const cv = document.createElement("canvas");
      cv.width = cols * cellW;
      cv.height = rows * (cellH + headerH);
      const ctx = cv.getContext("2d");
      ctx.fillStyle = "#141a26";
      ctx.fillRect(0, 0, cv.width, cv.height);
      ctx.font = "bold 14px monospace";
      for (let i = 0; i < cells.length; i++) {
        const c = i % cols;
        const r = Math.floor(i / cols);
        const x = c * cellW;
        const y = r * (cellH + headerH);
        ctx.fillStyle = "#1c2436";
        ctx.fillRect(x, y, cellW, headerH);
        ctx.fillStyle = "#eef4ff";
        ctx.fillText(cells[i].label, x + 10, y + 18);
        const img = new Image();
        await new Promise((res, rej) => { img.onload = res; img.onerror = rej; img.src = cells[i].dataUrl; });
        ctx.drawImage(img, x, y + headerH, cellW, cellH);
      }
      return cv.toDataURL("image/png");
    })()`);
    saveDataUrl(dataUrl, outPath);
  };

  let chrome: ChildProcess | null = null;
  try {
    const launched = await launchChrome(join(tmpDir, "profile"), "1024,1024", ["--hide-scrollbars", ...gpuArgs]);
    chrome = launched.chrome;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    await tab.send("Page.navigate", { url: `http://127.0.0.1:${port}/@hush-shader.html` });
    await tab.waitFor("window.__hushStudioReady === true", "studio ready", 30000);

    const loadUrl = (p: string) => `/@fs/${p}`;

    if (COMPARE_IDX >= 0) {
      const cells: { label: string; dataUrl: string }[] = [];
      for (const [idx, p] of [ASSET_PATH, ASSET_PATH_B].entries()) {
        const lbl = idx === 0 ? LABEL_A : LABEL_B;
        const info = await tab.eval<{ clips: string[] }>(`window.__hushStudio.load(${JSON.stringify(loadUrl(p))}, false)`);
        if (!REST_POSE && info.clips.includes("idle")) await tab.eval(`window.__hushStudio.play("idle", 0.0)`);
        await tab.eval(`window.__hushStudio.setBg("#1c2333", true)`);
        const sMatchF = await tab.eval<string>(`window.__hushStudio.renderPersp(480, 480, 32, [0, 18.0, 14.5], [0, 1.05, 0], 1.35)`);
        const sMatchB = await tab.eval<string>(`window.__hushStudio.renderPersp(480, 480, 32, [0, 18.0, -14.5], [0, 1.05, 0], 1.35)`);
        const sFront = await tab.eval<string>(`window.__hushStudio.renderPersp(480, 600, 26, [0, 1.15, 5.6], [0, 1.08, 0], 1.65)`);
        const sBack = await tab.eval<string>(`window.__hushStudio.renderPersp(480, 600, 26, [0, 1.15, -5.6], [0, 1.08, 0], 1.65)`);
        const s3q = await tab.eval<string>(`window.__hushStudio.renderPersp(480, 600, 26, [4.0, 1.30, 4.0], [0, 1.08, 0], 1.65)`);
        const cropZoom = async (src: string) => tab.eval<string>(`(async () => {
          const img = new Image();
          await new Promise((res, rej) => { img.onload = res; img.onerror = rej; img.src = ${JSON.stringify(src)}; });
          const cv = document.createElement("canvas");
          cv.width = 480; cv.height = 600;
          const ctx = cv.getContext("2d");
          ctx.imageSmoothingEnabled = false;
          ctx.drawImage(img, 160, 145, 160, 200, 0, 0, 480, 600);
          return cv.toDataURL("image/png");
        })()`);
        cells.push(
          { label: `${lbl} · Match Front 3x`, dataUrl: await cropZoom(sMatchF) },
          { label: `${lbl} · Match Back 3x`, dataUrl: await cropZoom(sMatchB) },
          { label: `${lbl} · Front`, dataUrl: sFront },
          { label: `${lbl} · Back`, dataUrl: sBack },
          { label: `${lbl} · 3/4`, dataUrl: s3q },
        );
      }
      await composeGrid(tab, "Compare", 5, 360, 450, cells, COMPARE_OUT);
      console.log("Saved comparison:", COMPARE_OUT);
      return;
    }

    const info = await tab.eval<{ clips: string[]; totalTris: number; meshNames: string[] }>(`window.__hushStudio.load(${JSON.stringify(loadUrl(ASSET_PATH))}, false)`);
    console.log("Loaded HUSH shader view:", JSON.stringify(info));
    await tab.eval(`window.__hushStudio.setBg("#243047", true)`);
    if (!REST_POSE && info.clips.includes("idle")) await tab.eval(`window.__hushStudio.play("idle", 0.0)`);

    const views: [string, string, [number, number, number]][] = [
      ["FRONT", "four_side_front.png", [0, 1.15, 5.65]],
      ["RIGHT", "four_side_right.png", [-5.65, 1.15, 0]],
      ["BACK", "four_side_back.png", [0, 1.15, -5.65]],
      ["LEFT", "four_side_left.png", [5.65, 1.15, 0]],
    ];
    const sideCells: { label: string; dataUrl: string }[] = [];
    for (const [lbl, fname, pos] of views) {
      const url = await tab.eval<string>(`window.__hushStudio.renderPersp(560, 780, 26, ${JSON.stringify(pos)}, [0, 1.10, 0], 1.65)`);
      saveDataUrl(url, join(OUT, fname));
      sideCells.push({ label: `HUSH (game shader) · ${lbl}`, dataUrl: url });
    }
    await composeGrid(tab, "Four Sides", 4, 560, 780, sideCells, join(OUT, "hush_four_sides.png"));

    const u3q = await tab.eval<string>(`window.__hushStudio.renderPersp(640, 820, 26, [3.9, 1.35, 4.1], [0, 1.10, 0], 1.65)`);
    saveDataUrl(u3q, join(OUT, "four_side_3q.png"));
    const uBust = await tab.eval<string>(`window.__hushStudio.renderPersp(640, 640, 24, [0.35, 1.94, 1.75], [0, 1.88, 0], 1.35)`);
    saveDataUrl(uBust, join(OUT, "four_side_bust.png"));
    const uMatch = await tab.eval<string>(`window.__hushStudio.renderPersp(640, 640, 32, [0, 18.0, 14.5], [0, 1.05, 0], 1.45)`);
    saveDataUrl(uMatch, join(OUT, "four_side_match_angle.png"));

    await tab.eval(`window.__hushStudio.setTeam(0xc8ff2e)`);
    const uLime = await tab.eval<string>(`window.__hushStudio.renderPersp(560, 780, 26, [0, 1.15, 5.65], [0, 1.10, 0], 1.65)`);
    saveDataUrl(uLime, join(OUT, "four_side_front_team_b_lime.png"));
    const uLimeBust = await tab.eval<string>(`window.__hushStudio.renderPersp(640, 640, 24, [0.35, 1.94, 1.75], [0, 1.88, 0], 1.35)`);
    saveDataUrl(uLimeBust, join(OUT, "four_side_bust_team_b_lime.png"));
    await tab.eval(`window.__hushStudio.setTeam(0xff4fd8)`);

    if (DO_CLIPS) {
      await tab.eval(`window.__hushStudio.setBg("#2a3852", false)`);
      const clipSamples: [string, number][] = [
        ["idle", 0.30],
        ["run", 0.00],
        ["run", 0.35],
        ["attack_ranged", 0.20],
        ["attack_ranged_2", 0.20],
        ["attack_ranged_3", 0.20],
        ["attack_melee", 0.25],
        ["attack_melee_2", 0.25],
        ["cast_line", 0.32],
        ["cast_cone", 0.30],
        ["cast_point", 0.34],
        ["cast_target", 0.28],
        ["cast_self", 0.50],
        ["dash", 0.18],
        ["hit", 0.22],
        ["uplink", 0.60],
        ["uplink_depart", 0.22],
        ["uplink_arrive", 0.14],
      ];
      const orthoDirs: [string, [number, number, number]][] = [
        ["F", [0, 1.15, 5.8]],
        ["R", [-5.8, 1.15, 0]],
        ["B", [0, 1.15, -5.8]],
        ["L", [5.8, 1.15, 0]],
      ];
      const clipCells: { label: string; dataUrl: string }[] = [];
      for (const [cn, ts] of clipSamples) {
        if (!info.clips.includes(cn)) continue;
        await tab.eval(`window.__hushStudio.play(${JSON.stringify(cn)}, ${ts})`);
        for (const [dl, dp] of orthoDirs) {
          const url = await tab.eval<string>(`window.__hushStudio.renderOrtho(260, 260, 1.42, ${JSON.stringify(dp)}, [0, 1.10, 0], 1.10)`);
          clipCells.push({ label: `${cn} @${ts.toFixed(2)}s [${dl}]`, dataUrl: url });
        }
      }
      const perSheet = 36;
      for (let s = 0; s < clipCells.length; s += perSheet) {
        const chunk = clipCells.slice(s, s + perSheet);
        await composeGrid(tab, "Clips", 4, 260, 260, chunk, join(OUT, `hush_four_side_clips_${Math.floor(s / perSheet) + 1}.png`));
      }
      console.log("Saved four-side clip sheets to", OUT);
    }
  } finally {
    if (chrome && chrome.exitCode === null) {
      try { process.kill(-chrome.pid!, "SIGKILL"); } catch {}
    }
    await vite.close();
    rmSync(tmpDir, { recursive: true, force: true });
  }
}

main().catch((e) => { console.error(e); process.exit(1); });
