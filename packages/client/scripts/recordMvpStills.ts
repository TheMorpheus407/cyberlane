// Headless WebGL Four-Side Shader Stills & Pose Contact Sheets for MVP using the exact game shader (`figureShader.ts` + `toon.ts`).
// Renders:
//   - Four sides (front, left, back, right) + 3/4 view in the real match shader (both standalone PNGs and a 4-side sheet)
//   - Four-side animation contact sheets across key MVP clips (idle, run, attack_ranged, attack_melee, cast_*, dash, hit, uplink)
//
// Usage:
//   MVP_STILLS_OUT=tmp/remote-out/mvp-stills npx tsx packages/client/scripts/recordMvpStills.ts
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { createServer } from "vite";
import { launchChrome, Tab } from "./cdp.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const OUT = process.env.MVP_STILLS_OUT ?? join(repo, "tmp", "remote-out", "mvp-stills");
const ASSET = process.env.MVP_ASSET ?? "art/models/operatives/mvp/mvp.glb";
const ANGLE = process.env.MVP_ANGLE ?? "gl";

const STUDIO_HTML = `<!doctype html>
<html>
<head>
<meta charset="utf-8" />
<style>
  html, body { margin: 0; padding: 0; overflow: hidden; background: #263248; }
  canvas { display: block; width: 100vw; height: 100vh; }
</style>
</head>
<body>
<canvas id="c"></canvas>
<script type="module" src="/@mvp-studio-entry.ts"></script>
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
import { blendHeadNormals, ledMaskTexture, smoothedNormals } from "/src/game/toon.ts";

const canvas = document.getElementById("c") as HTMLCanvasElement;
const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, alpha: false, preserveDrawingBuffer: true, powerPreference: "high-performance" });
renderer.setPixelRatio(1);
renderer.setSize(900, 900, false);

const scene = new THREE.Scene();
scene.background = new THREE.Color("#2b3954");

const floorMesh = new THREE.Mesh(
  new THREE.CircleGeometry(1.35, 64).rotateX(-Math.PI / 2),
  new THREE.MeshBasicMaterial({ color: 0x1e2940, transparent: true, opacity: 0.85 }),
);
floorMesh.position.y = -0.002;
scene.add(floorMesh);

const ringMesh = new THREE.Mesh(
  new THREE.RingGeometry(0.62, 0.66, 64).rotateX(-Math.PI / 2),
  new THREE.MeshBasicMaterial({ color: 0xff5fd8, transparent: true, opacity: 0.50 }),
);
ringMesh.position.y = 0.001;
scene.add(ringMesh);

const camera = new THREE.PerspectiveCamera(26, 1, 0.05, 60);
scene.add(camera);
const root = new THREE.Group();
scene.add(root);

const outlineUniforms = {
  widthPx: { value: 1.65 },
  resolution: { value: new THREE.Vector2(900, 900) },
  inkColor: { value: new THREE.Color("#14111e") },
};

const spec = (table as any).figures.mvp;
const glbUrl = "/@fs/${join(repo, ASSET)}";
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
    const toonN = smoothedNormals(geo, hasHeadSkin ? 4 : 0);
    if (hasHeadSkin) {
      const hc = new THREE.Vector3().fromArray(spec.head).add(new THREE.Vector3().fromArray(spec.headTop)).multiplyScalar(0.5);
      const hr = Math.max(0.08, (spec.headTop[1] - spec.head[1]) * 0.5);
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
      base.anisotropy = 8;
      let led = ZERO_LED_TEX;
      if (mat.emissiveMap) {
        const img = mat.emissiveMap.image;
        if (img && img.width > 128) led = ledMaskTexture(img, 1024);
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

  const teamColor = new THREE.Color(0xff4fd8);
  const faceY = spec.head[1] ?? 1.50;
  const faceMats: THREE.ShaderMaterial[] = [];

  dstMeshes.forEach((m, i) => {
    m.frustumCulled = false;
    const sps = slotsMap.get(srcMeshes[i]) ?? [];
    const mats: THREE.ShaderMaterial[] = [];
    const ols: THREE.ShaderMaterial[] = [];
    for (const sp of sps) {
      // Exact match shader (stageMode = false, laneRim = 0.65 for rich match readability)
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
        laneRim: 0.65,
      });
      mats.push(sm);
      const om = createFigureOutlineMaterial(sp.base, sp.kind, outlineUniforms);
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
  const mixer = new THREE.AnimationMixer(model);
  const clipMap = new Map<string, THREE.AnimationClip>();
  for (const cl of gltf.animations) clipMap.set(cl.name, cl);
  const helpers: [THREE.Object3D, THREE.Object3D][] = [];
  for (const hb of spec.helpers ?? []) {
    const h = model.getObjectByName(hb);
    const j = model.getObjectByName(hb.slice(0, -4));
    if (h && j) helpers.push([h, j]);
  }
  let curAction: THREE.AnimationAction | null = null;

  (window as any).__mvpStudio = {
    clips: [...clipMap.keys()],
    renderShot(opts: { angleDeg: number; elevDeg?: number; dist?: number; targetY?: number; clip?: string | null; frac?: number; expr?: "smirk" | "focus" | "happy" | "startled"; width?: number; height?: number }) {
      const w = opts.width ?? 900;
      const h = opts.height ?? 900;
      renderer.setSize(w, h, false);
      outlineUniforms.resolution.value.set(w, h);
      camera.aspect = w / h;
      camera.updateProjectionMatrix();

      if (curAction) { curAction.stop(); curAction = null; }
      if (opts.clip && clipMap.has(opts.clip)) {
        const cl = clipMap.get(opts.clip)!;
        curAction = mixer.clipAction(cl);
        curAction.reset().play();
        curAction.time = Math.min(cl.duration - 1e-4, Math.max(0, (opts.frac ?? 0) * cl.duration));
        mixer.update(0);
        for (const [hb, jb] of helpers) hb.quaternion.identity().slerp(jb.quaternion, 0.5);
      } else {
        mixer.stopAllAction();
      }
      const [ox, oy] = FACE_EXPR_UV_OFFSET[opts.expr ?? "smirk"];
      for (const fm of faceMats) (fm.uniforms.exprOffset.value as THREE.Vector2).set(ox, oy);

      const a = (opts.angleDeg * Math.PI) / 180;
      const e = ((opts.elevDeg ?? 6) * Math.PI) / 180;
      const d = opts.dist ?? 4.9;
      const ty = opts.targetY ?? 0.94;
      camera.position.set(Math.sin(a) * Math.cos(e) * d, ty + Math.sin(e) * d, Math.cos(a) * Math.cos(e) * d);
      camera.lookAt(0, ty, 0);
      renderer.render(scene, camera);
      return canvas.toDataURL("image/png");
    },
  };
  (window as any).__mvpReady = true;
}

boot().catch((e) => { (window as any).__mvpErr = String(e); console.error(e); });
`;

let chromePid: number | undefined;
let tmpDir: string | undefined;
function cleanup(): void {
  if (chromePid) { try { process.kill(-chromePid, "SIGKILL"); } catch {} }
  if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
}

async function main(): Promise<void> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), "mvp-stills-"));
  const vite = await createServer({
    root: clientDir,
    logLevel: "silent",
    server: { port: 0, fs: { allow: [repo] } },
    plugins: [{
      name: "mvp-studio",
      resolveId(id) { if (id === "/@mvp-studio-entry.ts") return id; return null; },
      load(id) { if (id === "/@mvp-studio-entry.ts") return STUDIO_ENTRY; return null; },
      configureServer(server) {
        server.middlewares.use((req, res, next) => {
          if (req.url === "/@mvp-studio") {
            res.setHeader("Content-Type", "text/html");
            res.end(STUDIO_HTML);
            return;
          }
          next();
        });
      },
    }],
  });
  await vite.listen();
  const addr = vite.httpServer?.address();
  const port = typeof addr === "object" && addr ? addr.port : 5173;
  const gpuArgs = ANGLE === "swiftshader"
    ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
    : ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"];
  const launched = await launchChrome(join(tmpDir, "prof"), "900,900", ["--hide-scrollbars", ...gpuArgs]);
  chromePid = launched.chrome.pid;
  try {
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    await tab.send("Page.navigate", { url: `http://127.0.0.1:${port}/@mvp-studio` });
    await tab.waitFor("window.__mvpReady || window.__mvpErr", "studio ready", 30000);
    const err = await tab.eval<string | null>("window.__mvpErr ?? null");
    if (err) throw new Error(err);

    const saveShot = async (name: string, opts: Record<string, unknown>) => {
      const dataUrl = await tab.eval<string>(`window.__mvpStudio.renderShot(${JSON.stringify(opts)})`);
      writeFileSync(join(OUT, name), Buffer.from(dataUrl.split(",")[1], "base64"));
    };

    // Four sides + 3/4 view in the real game shader!
    const views: [string, number, number][] = [
      ["still_front.png", 0, 5],
      ["still_3q.png", 35, 7],
      ["still_left.png", 90, 5],
      ["still_back.png", 180, 5],
      ["still_right.png", -90, 5],
      ["still_match_angle.png", 32, 38],
      ["still_bust.png", 15, 4],
    ];
    for (const [fn, ang, elev] of views) {
      const isBust = fn === "still_bust.png";
      await saveShot(fn, {
        angleDeg: ang,
        elevDeg: elev,
        dist: isBust ? 2.15 : 5.05,
        targetY: isBust ? 1.56 : 0.99,
        clip: "idle",
        frac: 0.0,
        expr: "smirk",
      });
    }

    // Pose check across all core clips (front + side + back)
    const clipChecks: [string, number, "smirk" | "focus" | "happy" | "startled"][] = [
      ["run", 0.25, "smirk"],
      ["attack_ranged", 0.30, "focus"],
      ["attack_melee", 0.25, "focus"],
      ["attack_melee_2", 0.25, "focus"],
      ["cast_line", 0.35, "focus"],
      ["cast_cone", 0.35, "focus"],
      ["cast_point", 0.36, "focus"],
      ["cast_target", 0.35, "smirk"],
      ["dash", 0.30, "happy"],
      ["cast_self", 0.55, "focus"],
      ["uplink", 0.25, "smirk"],
      ["hit", 0.25, "startled"],
    ];
    const clips = await tab.eval<string[]>("window.__mvpStudio.clips");
    for (const [cn, frac, expr] of clipChecks) {
      if (!clips.includes(cn)) continue;
      for (const [sTag, ang] of [["f", 22], ["r", -90], ["b", 170]] as const) {
        await saveShot(`pose_${cn}_${sTag}.png`, {
          angleDeg: ang,
          elevDeg: 8,
          dist: 5.4,
          targetY: 1.00,
          clip: cn,
          frac,
          expr,
          width: 480,
          height: 480,
        });
      }
    }
    console.log("Saved MVP game-shader stills to", OUT);
  } finally {
    await vite.close();
    cleanup();
  }
}

main().catch((e) => { console.error(e); cleanup(); process.exit(1); });
