// Renders VOLTY (art/models/operatives/volty/volty.glb) from four sides + 3/4 using the exact game shader
// (figureShader.ts + toon.ts outlines) in headless Chromium WebGL. Zero changes to game source files.
//
// Usage:
//   VOLTY_OUT=tmp/remote-out/volty-four-side VOLTY_TAG=build npx tsx packages/client/scripts/renderVoltyFourSide.ts
import type { ChildProcess } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { createServer } from "vite";
import { launchChrome, Tab } from "./cdp.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const OUT = process.env.VOLTY_OUT ?? join(repo, "tmp", "remote-out", "volty-four-side");
const TAG = process.env.VOLTY_TAG ?? "new";
const GLB_REL = process.env.VOLTY_GLB ?? "art/models/operatives/volty/volty.glb";
const ANGLE = process.env.V4_ANGLE ?? "gl";

const HTML = `<!doctype html>
<html>
<head>
<meta charset="utf-8" />
<style>
  html, body { margin: 0; padding: 0; overflow: hidden; background: #263147; }
  canvas { display: block; width: 100vw; height: 100vh; }
</style>
</head>
<body>
<canvas id="c"></canvas>
<script type="module" src="/@volty-studio-entry.ts"></script>
</body>
</html>`;

const ENTRY = `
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
renderer.setSize(768, 768, false);

const scene = new THREE.Scene();
scene.background = new THREE.Color("#2b364d");

const floor = new THREE.Mesh(
  new THREE.CircleGeometry(1.4, 64).rotateX(-Math.PI / 2),
  new THREE.MeshBasicMaterial({ color: 0x1e273a, transparent: true, opacity: 0.85 }),
);
floor.position.y = -0.002;
scene.add(floor);

const shadowDisc = new THREE.Mesh(
  new THREE.PlaneGeometry(1.16, 1.16).rotateX(-Math.PI / 2),
  new THREE.ShaderMaterial({
    vertexShader: "varying vec2 vUv; void main(){ vUv=uv; gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0); }",
    fragmentShader: "varying vec2 vUv; void main(){ float d=length((vUv-0.5)*2.0); float a=smoothstep(1.0,0.10,d); gl_FragColor=vec4(0.01,0.015,0.03,a*a*0.72); }",
    transparent: true,
    depthWrite: false,
  }),
);
shadowDisc.position.y = 0.001;
scene.add(shadowDisc);

const orthoCam = new THREE.OrthographicCamera(-1.15, 1.15, 1.15, -1.15, 0.05, 40);
scene.add(orthoCam);
const root = new THREE.Group();
scene.add(root);

const outlineUniforms = {
  widthPx: { value: 1.9 },
  resolution: { value: new THREE.Vector2(768, 768) },
  inkColor: { value: new THREE.Color("#14111a") },
};

const spec = (table as any).figures.volty;
const glbUrl = "/@fs/${join(repo, GLB_REL)}";

async function boot() {
  const gltf = await new GLTFLoader().loadAsync(glbUrl);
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
    if (hasHeadSkin) {
      const hc = new THREE.Vector3().fromArray(spec.head).add(new THREE.Vector3().fromArray(spec.headTop)).multiplyScalar(0.5);
      const hr = (spec.headTop[1] - spec.head[1]) * 0.5;
      blendHeadNormals(m, toonN, { center: hc, radii: new THREE.Vector3(hr * 0.78, hr * 1.05, hr * 0.85), neckY: spec.neck[1] });
    }
    geo.setAttribute("toonNormal", new THREE.BufferAttribute(toonN, 3));
    geo.setAttribute("outlineNormal", new THREE.BufferAttribute(smoothedNormals(geo, hasHeadSkin ? 2 : 0), 3));

    const slotSpecs = [];
    for (const rawMat of rawMats) {
      const mat = rawMat as THREE.MeshStandardMaterial;
      const kind = inferMaterialKind(m.name, mat.name, isBody);
      const base = (mat.map as THREE.Texture | null) ?? ZERO_LED_TEX;
      base.colorSpace = THREE.SRGBColorSpace;
      base.anisotropy = 4;
      let led = ZERO_LED_TEX;
      if (mat.emissiveMap) {
        const img = mat.emissiveMap.image;
        if (img && img.width > 128) led = ledMaskTexture(img, 1024);
        else { led = mat.emissiveMap; led.colorSpace = THREE.NoColorSpace; led.magFilter = THREE.NearestFilter; led.minFilter = THREE.NearestFilter; led.generateMipmaps = false; led.needsUpdate = true; }
      }
      let orm = NEUTRAL_ORM_TEX;
      const ormSrc = mat.roughnessMap ?? mat.metalnessMap ?? mat.aoMap;
      if (ormSrc) { orm = ormSrc; orm.colorSpace = THREE.NoColorSpace; orm.anisotropy = 4; }
      let normal: THREE.Texture | null = null;
      if (mat.normalMap) { normal = mat.normalMap; normal.colorSpace = THREE.NoColorSpace; normal.anisotropy = 4; }
      slotSpecs.push({ base, led, orm, normal, kind });
    }
    slotsMap.set(m, slotSpecs);
  }

  const model = cloneSkinned(srcScene);
  const dstMeshes: THREE.Mesh[] = [];
  model.traverse((o) => { if ((o as THREE.Mesh).isMesh) dstMeshes.push(o as THREE.Mesh); });

  const teamColor = new THREE.Color(0xff4fd8);
  const faceY = spec.head[1] ?? spec.height * 0.6;
  const allMats: THREE.ShaderMaterial[] = [];

  dstMeshes.forEach((m, i) => {
    m.frustumCulled = false;
    const sps = slotsMap.get(srcMeshes[i]) ?? [];
    const mats: THREE.ShaderMaterial[] = [];
    const ols: THREE.ShaderMaterial[] = [];
    for (const sp of sps) {
      // Exact match shader (stageMode: false) so stills match live gameplay shading & outline!
      const sm = createFigureMaterial({
        baseMap: sp.base,
        ledMap: sp.led,
        ormMap: sp.orm,
        normalMap: sp.normal,
        kind: sp.kind,
        teamColor,
        stageMode: false,
        faceY,
        ledCore: 0.68,
      });
      allMats.push(sm);
      mats.push(sm);
      const om = createFigureOutlineMaterial(sp.base, sp.kind, outlineUniforms);
      ols.push(om);
    }
    m.material = mats.length === 1 ? mats[0] : mats;
    const olMat = ols.length === 1 ? ols[0] : ols;
    const skinned = m as THREE.SkinnedMesh;
    const ol = skinned.isSkinnedMesh ? new THREE.SkinnedMesh(m.geometry, olMat) : new THREE.Mesh(m.geometry, olMat);
    if (skinned.isSkinnedMesh) (ol as THREE.SkinnedMesh).bind(skinned.skeleton, skinned.bindMatrix);
    ol.frustumCulled = false;
    m.add(ol);
  });

  root.add(model);

  const mixer = new THREE.AnimationMixer(model);
  const clipMap = new Map<string, THREE.AnimationClip>();
  for (const cl of gltf.animations) clipMap.set(cl.name, cl);
  const helpers: [THREE.Object3D, THREE.Object3D][] = [];
  for (const h of spec.helpers ?? []) {
    const hb = model.getObjectByName(h);
    const jb = model.getObjectByName(h.slice(0, -4));
    if (hb && jb) helpers.push([hb, jb]);
  }
  let curAction: THREE.AnimationAction | null = null;

  function poseClip(name: string | null, tSec = 0) {
    if (curAction) { curAction.stop(); curAction = null; }
    if (name && clipMap.has(name)) {
      curAction = mixer.clipAction(clipMap.get(name)!);
      curAction.play();
      curAction.time = tSec;
      mixer.update(0);
    }
    for (const [hb, jb] of helpers) hb.quaternion.identity().slerp(jb.quaternion, 0.5);
    root.updateMatrixWorld(true);
  }

  function renderAngle(yawDeg: number, elevDeg = 6, teamHex = 0xff4fd8, size = 768, clipName: string | null = "idle", tSec = 0): string {
    poseClip(clipName, tSec);
    for (const m of allMats) (m.uniforms.teamColor.value as THREE.Color).setHex(teamHex);
    renderer.setSize(size, size, false);
    outlineUniforms.resolution.value.set(size, size);
    const half = Math.max(1.08, (spec.height ?? 1.7) * 0.64);
    orthoCam.left = -half; orthoCam.right = half; orthoCam.top = half; orthoCam.bottom = -half;
    orthoCam.updateProjectionMatrix();
    const cy = (spec.height ?? 1.7) * 0.50;
    const dist = 8.0;
    const yr = yawDeg * Math.PI / 180;
    const er = elevDeg * Math.PI / 180;
    orthoCam.position.set(Math.sin(yr) * Math.cos(er) * dist, cy + Math.sin(er) * dist, Math.cos(yr) * Math.cos(er) * dist);
    orthoCam.lookAt(0, cy, 0);
    renderer.render(scene, orthoCam);
    return canvas.toDataURL("image/png").split(",")[1];
  }

  (window as any).__VOLTY_STUDIO = {
    ready: true,
    tris: Math.round(totalTris),
    clips: [...clipMap.keys()],
    renderAngle,
  };
}

boot().catch((e) => { console.error(e); (window as any).__VOLTY_ERR = String(e); });
`;

let chromePid: number | undefined;
let tmpDir: string | undefined;
function cleanup(): void {
  if (chromePid) { try { process.kill(-chromePid, "SIGKILL"); } catch {} }
  if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
}
for (const sig of ["SIGINT", "SIGTERM"] as const) process.on(sig, () => (cleanup(), process.exit(130)));

async function main(): Promise<void> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), "volty-4side-"));
  const vite = await createServer({
    root: clientDir,
    server: { port: 0, host: "127.0.0.1", fs: { allow: [repo] } },
    logLevel: "error",
    plugins: [{
      name: "volty-studio-virtual",
      configureServer(server) {
        server.middlewares.use((req, res, next) => {
          if (req.url === "/studio.html") {
            res.setHeader("Content-Type", "text/html");
            res.end(HTML);
            return;
          }
          next();
        });
      },
      resolveId(id) {
        if (id === "/@volty-studio-entry.ts") return id;
        return null;
      },
      load(id) {
        if (id === "/@volty-studio-entry.ts") return ENTRY;
        return null;
      },
    }],
  });
  await vite.listen();
  const addr = vite.httpServer?.address();
  const port = typeof addr === "object" && addr ? addr.port : 5173;
  let chrome: ChildProcess | null = null;
  try {
    const gpuArgs = ANGLE === "swiftshader"
      ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
      : ANGLE === "vulkan"
        ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
        : ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"];
    const launched = await launchChrome(join(tmpDir, "profile"), "800,800", ["--hide-scrollbars", ...gpuArgs]);
    chrome = launched.chrome;
    chromePid = chrome.pid;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    tab.on((method, params) => {
      if (method === "Runtime.exceptionThrown") console.error("PAGE EXCEPTION:", JSON.stringify(params));
      else if (method === "Runtime.consoleAPICalled" && params.type === "error") {
        const args = (params.args as { value?: string; description?: string }[] | undefined) ?? [];
        console.error("PAGE ERROR:", args.map((a) => a.value ?? a.description ?? "").join(" "));
      }
    });
    await tab.send("Page.navigate", { url: `http://127.0.0.1:${port}/studio.html` });
    await tab.waitFor("window.__VOLTY_STUDIO?.ready || window.__VOLTY_ERR", "studio ready", 30000);
    const err = await tab.eval<string | null>("window.__VOLTY_ERR ?? null");
    if (err) throw new Error(err);

    const meta = await tab.eval<{ tris: number; clips: string[] }>("({tris: window.__VOLTY_STUDIO.tris, clips: window.__VOLTY_STUDIO.clips})");
    console.log("VOLTY 4-SIDE META:", JSON.stringify(meta));

    const views: [string, number, number, number][] = [
      ["front", 0, 6, 0xff4fd8],
      ["right", 90, 6, 0xff4fd8],
      ["back", 180, 6, 0xff4fd8],
      ["left", -90, 6, 0xff4fd8],
      ["threeq", 35, 10, 0xff4fd8],
      ["match_angle", 32, 52, 0xff4fd8],
      ["front_lime", 0, 6, 0xc8ff2e],
    ];
    for (const [name, yaw, elev, col] of views) {
      const b64 = await tab.eval<string>(`window.__VOLTY_STUDIO.renderAngle(${yaw}, ${elev}, ${col}, 768, "idle", 0.0)`);
      writeFileSync(join(OUT, `${TAG}_${name}.png`), Buffer.from(b64, "base64"));
      console.log(`saved ${TAG}_${name}.png`);
    }
    writeFileSync(join(OUT, `${TAG}_meta.json`), JSON.stringify(meta, null, 2));
  } finally {
    await vite.close();
    if (chrome && chrome.exitCode === null) cleanup();
    else if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
  }
}

main().catch((e) => { console.error(e); cleanup(); process.exit(1); });
